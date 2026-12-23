#include "clockhands.h"

#include <QBackingStore>
#include <QGuiApplication>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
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
        if (!isExposed() || !m_hands)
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
            m_frame = wl_surface_frame(s);
            wl_callback_add_listener(m_frame, &listener, this);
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
            w->draw();
            Ticker::self().arm();
        }
    }
    QPointer<ClockHands> m_hands;
    std::unique_ptr<QBackingStore> m_store;
    wl_callback *m_frame = nullptr;
    bool m_behind = false;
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
}

ClockHands::~ClockHands() { delete m_window; }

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
        delete std::exchange(m_window, nullptr);
        setShown(false);
    }
    if (change == ItemSceneChange || change == ItemVisibleHasChanged)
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
        if (m_window) {   // the QML hands are back in the desktop's next frame: go after that, without a gap
            setShown(false);
            HandsWindow *old = std::exchange(m_window, nullptr);
            QTimer::singleShot(80, old, [old] { delete old; });
        }
        return;
    }
    const QPointF at = mapToScene(QPointF());
    const QRect r(at.toPoint(), QSize(qCeil(width()), qCeil(width())));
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
