#include "clockhands.h"

#include <QBackingStore>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QGuiApplication>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <qpa/qplatformwindow_p.h>

#include <wayland-client-protocol.h>

// ---------------------------------------------------------------- one timer for every clock
namespace
{
class Ticker : public QTimer
{
public:
    Ticker()
    {
        setSingleShot(true);
        setTimerType(Qt::PreciseTimer);
        connect(this, &QTimer::timeout, this, &Ticker::tick);
    }
    static Ticker &self()
    {
        static auto *t = new Ticker;   // outlives every window
        return *t;
    }
    void arm()   // just after the next full second
    {
        if (!isActive())
            start(1000 - int(QDateTime::currentMSecsSinceEpoch() % 1000) + 2);
    }
    void tick();
    QList<HandsWindow *> windows;
};
}

class HandsWindow : public QWindow
{
public:
    HandsWindow(ClockHands *hands, QWindow *parent)
        : QWindow(parent), m_hands(hands)
    {
        QSurfaceFormat f = format();
        f.setAlphaBufferSize(8);
        setFormat(f);
        setSurfaceType(RasterSurface);
        setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        m_store = std::make_unique<QBackingStore>(this);
        Ticker::self().windows.append(this);
    }
    ~HandsWindow() override
    {
        Ticker::self().windows.removeOne(this);
        forgetFrame();
    }

    // false: the last tick hasn't been on screen yet; the next one is drawn when it has
    bool draw()
    {
        if (!isExposed() || !m_hands || !m_hands->m_seen)
            return false;
        if (m_frame) {
            m_behind = true;
            return false;
        }
        const QRect all(QPoint(), size());
        if (all.isEmpty())
            return false;
        m_store->resize(size());
        m_store->beginPaint(all);
        {
            QPainter p(m_store->paintDevice());
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.fillRect(all, Qt::transparent);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setRenderHint(QPainter::Antialiasing);
            m_hands->paint(&p, width());
        }
        m_store->endPaint();
        auto *wl = nativeInterface<QNativeInterface::Private::QWaylandWindow>();
        if (::wl_surface *s = wl ? wl->surface() : nullptr) {
            static const wl_callback_listener listener{&HandsWindow::frameShown};
            if (m_ticks++ % 5 == 0) {   // seen? asking costs a few wakeups itself, so not every second
                m_frame = wl_surface_frame(s);
                wl_callback_add_listener(m_frame, &listener, this);
            }
        }
        m_store->flush(all);
        m_hands->setShown(true);
        return true;
    }
    void forgetFrame()
    {
        if (m_frame)
            wl_callback_destroy(m_frame);
        m_frame = nullptr;
        m_behind = false;
        m_ticks = 0;
    }

protected:
    void exposeEvent(QExposeEvent *) override
    {
        if (!isExposed())
            return;
        forgetFrame();   // a new surface, or one that lost its content
        draw();
        Ticker::self().arm();
    }

private:
    static void frameShown(void *data, wl_callback *, uint32_t)
    {
        auto *w = static_cast<HandsWindow *>(data);
        wl_callback_destroy(std::exchange(w->m_frame, nullptr));
        if (std::exchange(w->m_behind, false)) {   // was out of sight for a while
            w->m_ticks = 0;
            w->draw();
            Ticker::self().arm();
        }
    }
    QPointer<ClockHands> m_hands;
    std::unique_ptr<QBackingStore> m_store;
    wl_callback *m_frame = nullptr;
    bool m_behind = false;
    unsigned m_ticks = 0;
};

void Ticker::tick()
{
    bool any = false;
    for (HandsWindow *w : std::as_const(windows))
        any |= w->draw();
    if (any)
        arm();   // else: nobody sees a clock; the next shown frame starts it again
}

// ---------------------------------------------------------------- the item
ClockHands::ClockHands(QQuickItem *parent)
    : QQuickItem(parent)
{
    connect(this, &ClockHands::changed, this, &ClockHands::update_);
    m_again.setInterval(60000);
    connect(&m_again, &QTimer::timeout, this, [this] {
        const QRectF area = std::exchange(m_area, QRectF());
        m_again.stop();
        watchGlobal(area);
    });
}

ClockHands::~ClockHands()
{
    watchGlobal({});
    delete m_window;
}

static QString areaId(const ClockHands *h) { return QStringLiteral("clock-%1").arg(quintptr(h), 0, 16); }

void ClockHands::watchArea(const QRectF &area)
{
    const QScreen *s = window() ? window()->screen() : nullptr;   // the desktop surface fills its display
    watchGlobal(area.isEmpty() || !s ? QRectF() : area.translated(s->geometry().topLeft()));
}

void ClockHands::watchGlobal(const QRectF &area)
{
    if (area == m_area)
        return;
    auto bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.kde.KWin"), path = QStringLiteral("/ShelfGlass"), iface = QStringLiteral("org.shelf.Glass");
    if (!m_listening)
        m_listening = bus.connect(service, path, iface, QStringLiteral("AreaSeen"), this, SLOT(onAreaSeen(QString,bool)));
    m_area = area;
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, QStringLiteral("WatchArea"));
    m << areaId(this) << area.x() << area.y() << area.width() << area.height();
    m.setAutoStartService(false);
    if (area.isEmpty()) {
        m_again.stop();
        m_seen = true;
        bus.call(m, QDBus::NoBlock);
        return;
    }
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (w->isError())   // no effect to ask
            setSeen(true);
    });
}

void ClockHands::onAreaSeen(const QString &id, bool seen)
{
    if (id == areaId(this) && !m_area.isEmpty())
        setSeen(seen);
}

void ClockHands::setSeen(bool seen)
{
    seen ? m_again.stop() : m_again.start();
    if (seen == m_seen)
        return;
    m_seen = seen;
    if (seen && m_window) {
        m_window->forgetFrame();
        m_window->draw();
        Ticker::self().arm();
    }
}

ClockHands::Angles ClockHands::anglesAt(const QTime &t)
{
    return {(t.hour() % 12 + t.minute() / 60.0) * 30, (t.minute() + t.second() / 60.0) * 6, t.second() * 6.0};
}

void ClockHands::paint(QPainter *p, qreal size) const
{
    const qreal r = size / 2;
    const Angles a = anglesAt(QDateTime::currentDateTimeUtc().toTimeZone(m_tz).time());
    p->translate(r, r);
    p->setPen(Qt::NoPen);
    const auto hand = [&](qreal angle, qreal width, qreal length, qreal tail, const QColor &c) {
        p->save();
        p->rotate(angle);
        p->setBrush(c);
        p->drawRoundedRect(QRectF(-width / 2, tail - length, width, length), width / 2, width / 2);
        p->restore();
    };
    hand(a.hour, m_hourWidth, r * 0.55, m_hourWidth / 2, m_ink);
    hand(a.minute, m_minuteWidth, r * 0.82, m_minuteWidth / 2, m_ink);
    hand(a.second, 1, r * 0.9, r * 0.12, m_second);
    p->setBrush(m_second);
    p->drawEllipse(QPointF(), m_capSize / 2, m_capSize / 2);
}

void ClockHands::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange) {   // the parent surface is another one (or none)
        watchGlobal({});
        delete std::exchange(m_window, nullptr);
        setShown(false);
        disconnect(m_screen);
        if (data.window)
            m_screen = connect(data.window, &QWindow::screenChanged, this, &ClockHands::followScreen);
        followScreen(data.window ? data.window->screen() : nullptr);
    }
    if (change == ItemSceneChange || change == ItemVisibleHasChanged)
        QMetaObject::invokeMethod(this, &ClockHands::update_, Qt::QueuedConnection);
}

// A monitor that comes or goes moves the others: shelf-glass must watch the clock's new place
void ClockHands::followScreen(QScreen *s)
{
    disconnect(m_moved);
    if (s)
        m_moved = connect(s, &QScreen::geometryChanged, this, &ClockHands::update_, Qt::QueuedConnection);
    QMetaObject::invokeMethod(this, &ClockHands::update_, Qt::QueuedConnection);
}

void ClockHands::geometryChange(const QRectF &now, const QRectF &old)
{
    QQuickItem::geometryChange(now, old);
    QMetaObject::invokeMethod(this, &ClockHands::update_, Qt::QueuedConnection);
}

void ClockHands::setShown(bool shown)
{
    if (shown == m_shown)
        return;
    m_shown = shown;
    Q_EMIT shownChanged();
}

void ClockHands::update_()
{
    static const bool wayland = QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
    m_tz = m_zone.isEmpty() ? QTimeZone(QTimeZone::LocalTime) : QTimeZone(m_zone.toUtf8());
    if (!m_tz.isValid())
        m_tz = QTimeZone(QTimeZone::LocalTime);
    if (!wayland || !m_live || !isVisible() || !window() || !window()->isVisible() || width() < 1) {
        watchArea({});
        if (m_window) {   // the QML hands are back in the desktop's next frame: go after that, without a gap
            setShown(false);
            HandsWindow *old = std::exchange(m_window, nullptr);
            QTimer::singleShot(80, old, [old] { delete old; });
        }
        return;
    }
    const QPointF at = mapToScene(QPointF());
    const QRect r(at.toPoint(), QSize(qCeil(width()), qCeil(width())));
    watchArea(r);
    if (!m_window) {
        m_window = new HandsWindow(this, window());
        m_window->setGeometry(r);
        m_window->show();
        window()->requestUpdate();   // a new subsurface appears with its parent's next commit
        return;
    }
    if (m_window->geometry() != r) {
        m_window->setGeometry(r);
        window()->requestUpdate();
    }
    m_window->forgetFrame();   // new colours or size: now, not with the next second
    m_window->draw();
}
