#include "glasslink.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QTimer>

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
    bus.connect(service, path, iface, u"BarStaysScreens"_s, this, SLOT(onBarStaysScreens(QStringList)));
    auto *kwin = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(kwin, &QDBusServiceWatcher::serviceRegistered, this, [this] {   // KWin starts anew after a crash and knows nothing
        if (m_barWanted)
            QTimer::singleShot(2000, this, &GlassLink::askBarHides);   // its effects come after its name
        if (m_staysWanted)
            QTimer::singleShot(2000, this, &GlassLink::askBarStays);
        onBarStaysScreens({});
    });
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

void GlassLink::onBarStaysScreens(const QStringList &screens)
{
    if (screens == m_stays)
        return;
    m_stays = screens;
    Q_EMIT barStaysChanged();
}

void GlassLink::setBarStays(bool on)
{
    if (on == m_staysWanted)
        return;
    m_staysWanted = on;
    askBarStays();
}

void GlassLink::askBarStays()
{
    const QString service = u"org.kde.KWin"_s, path = u"/ShelfGlass"_s, iface = u"org.shelf.Glass"_s;
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, u"SetBarStays"_s);
    m << m_staysWanted;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
    // a shell that starts anew finds the windows as they were, and no change is signalled
    QDBusMessage get = QDBusMessage::createMethodCall(service, path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    get << iface << u"BarStays"_s;
    get.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (const QDBusPendingReply<QDBusVariant> r = *w; r.isValid())
            onBarStaysScreens(r.value().variant().toStringList());
    });
}

void GlassLink::setDark(bool dark)
{
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, u"SetDark"_s);
    m << dark;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

void GlassLink::setBarHides(bool on)
{
    if (on == m_barWanted)
        return;
    const bool before = barHides();
    m_barWanted = on;
    m_barPossible = true;
    askBarHides();
    if (before != barHides())
        Q_EMIT barHidesChanged();
}

void GlassLink::askBarHides()
{
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, u"SetBarHides"_s);
    m << m_barWanted;
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const bool before = barHides();
        m_barPossible = !w->isError();
        if (before != barHides())
            Q_EMIT barHidesChanged();
    });
}

void GlassLink::tileWindow(const QString &uuid, const QString &action)
{
    QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, u"TileWindow"_s);
    m << uuid << action;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}
