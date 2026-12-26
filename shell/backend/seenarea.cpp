#include "seenarea.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QQuickWindow>
#include <QScreen>

#include <utility>

static QDBusMessage watchCall(const QString &id, const QRectF &area)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                                    QStringLiteral("org.shelf.Glass"), QStringLiteral("WatchArea"));
    m << id << area.x() << area.y() << area.width() << area.height();
    m.setAutoStartService(false);
    return m;
}

SeenArea::SeenArea(QQuickItem *parent)
    : QQuickItem(parent)
{
    connect(this, &SeenArea::changed, this, &SeenArea::later);
    m_again.setInterval(60000);
    connect(&m_again, &QTimer::timeout, this, [this] { ask(std::exchange(m_area, QRectF())); });
}

SeenArea::~SeenArea()
{
    if (!m_area.isEmpty())
        QDBusConnection::sessionBus().call(watchCall(id(), {}), QDBus::NoBlock);
}

void SeenArea::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemSceneChange) {
        disconnect(m_shown);
        if (data.window)
            m_shown = connect(data.window, &QWindow::visibleChanged, this, &SeenArea::later);
    }
    if (change == ItemSceneChange || change == ItemVisibleHasChanged)
        later();
}

void SeenArea::geometryChange(const QRectF &now, const QRectF &old)
{
    QQuickItem::geometryChange(now, old);
    later();
}

void SeenArea::update_()
{
    const bool shown = isVisible() && window() && window()->isVisible();
    const QScreen *s = shown && m_onDesktop && width() >= 1 && height() >= 1 ? window()->screen() : nullptr;
    ask(s ? mapRectToScene(boundingRect()).translated(s->geometry().topLeft()) : QRectF());
    setSeen(m_uncovered);
}

void SeenArea::ask(const QRectF &area)
{
    if (area == m_area)
        return;
    auto bus = QDBusConnection::sessionBus();
    m_area = area;
    if (area.isEmpty()) {
        m_again.stop();
        bus.call(watchCall(id(), {}), QDBus::NoBlock);
        setSeen(true);
        return;
    }
    if (!m_listening)
        m_listening = bus.connect(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"), QStringLiteral("org.shelf.Glass"),
                                  QStringLiteral("AreaSeen"), this, SLOT(onAreaSeen(QString,bool)));
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(watchCall(id(), area), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (w->isError())   // no effect to ask
            setSeen(true);
    });
}

void SeenArea::onAreaSeen(const QString &of, bool seen)
{
    if (of == id() && !m_area.isEmpty())
        setSeen(seen);
}

void SeenArea::setSeen(bool uncovered)
{
    m_uncovered = uncovered;
    uncovered ? m_again.stop() : m_again.start();
    const bool seen = uncovered && isVisible() && window() && window()->isVisible();
    if (std::exchange(m_seen, seen) != seen)
        Q_EMIT seenChanged();
}
