#include "networktime.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

using namespace Qt::StringLiterals;

static const QString kName = u"org.freedesktop.timedate1"_s, kPath = u"/org/freedesktop/timedate1"_s, kProps = u"org.freedesktop.DBus.Properties"_s;

NetworkTime::NetworkTime(const QDBusConnection &bus, QObject *parent) : QObject(parent), m_bus(bus)
{
    m_bus.connect(kName, kPath, kProps, u"PropertiesChanged"_s, this, SLOT(refresh()));
    refresh();
}

void NetworkTime::refresh()
{
    auto m = QDBusMessage::createMethodCall(kName, kPath, kProps, u"GetAll"_s);
    m << kName;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        m_can = r.isValid() && r.value().value(u"CanNTP"_s).toBool();
        m_on = r.isValid() && r.value().value(u"NTP"_s).toBool();
        Q_EMIT changed();
    });
}

void NetworkTime::set(bool on)
{
    if (m_busy || !m_can || on == m_on)
        return;
    m_busy = true;
    m_problem.clear();
    Q_EMIT changed();
    auto m = QDBusMessage::createMethodCall(kName, kPath, kName, u"SetNTP"_s);
    m << on << true;
    m.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 5 * 60 * 1000), this);   // somebody types a password meanwhile
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_busy = false;
        const QDBusError e = w->error();
        // cancelled: nothing was wrong
        if (e.isValid() && !e.name().contains(u"InteractiveAuthorizationRequired"_s) && e.type() != QDBusError::AccessDenied)
            m_problem = tr("This couldn\u2019t be changed: %1").arg(e.message());
        refresh();
    });
}
