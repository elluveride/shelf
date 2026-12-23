#include "glasslink.h"

#include <QDBusConnection>
#include <QDBusMessage>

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
}

void GlassLink::tileWindow(const QString &uuid, const QString &action)
{
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, u"TileWindow"_s);
    m << uuid << action;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}
