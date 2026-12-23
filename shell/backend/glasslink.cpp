#include "glasslink.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

GlassLink::GlassLink(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    const QString service = u"org.kde.KWin"_s, path = u"/ShelfGlass"_s, iface = u"org.shelf.Glass"_s;
    bus.connect(service, path, iface, u"FullScreenEdge"_s, this, SIGNAL(fullScreenEdge(QString,bool)));
    bus.connect(service, path, iface, u"FullScreenEdgeGone"_s, this, SIGNAL(fullScreenEdgeGone(QString)));
    bus.connect(service, path, iface, u"TileMenuRequested"_s, this,
                SIGNAL(tileMenuRequested(QString,QString,double,double,bool,bool,int,QStringList)));
    bus.connect(service, path, iface, u"TileMenuLeft"_s, this, SIGNAL(tileMenuLeft(bool)));
    bus.connect(service, path, iface, u"FullScreenScreens"_s, this, SLOT(onFullScreenScreens(QStringList)));
    QDBusMessage get = QDBusMessage::createMethodCall(service, path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    get << iface << u"FullScreen"_s;
    get.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(get, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (const QDBusPendingReply<QDBusVariant> r = *w; r.isValid())
            onFullScreenScreens(r.value().variant().toStringList());
    });
}

void GlassLink::onFullScreenScreens(const QStringList &screens)
{
    if (screens == m_fullScreen)
        return;
    m_fullScreen = screens;
    Q_EMIT fullScreenScreensChanged();
}

void GlassLink::setDark(bool dark)
{
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, u"SetDark"_s);
    m << dark;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

void GlassLink::tileWindow(const QString &uuid, const QString &action)
{
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, u"TileWindow"_s);
    m << uuid << action;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}
