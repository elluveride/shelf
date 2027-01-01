#include "power.h"
#include "hardware.h"   // the shell's

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

std::optional<Battery> Battery::read(const QString &sys)
{
    const QStringList dirs = Hardware::batteries(sys + u"/class/power_supply"_s);
    const Hardware::Charge charge = Hardware::charge(dirs);
    if (!charge.present)
        return {};
    Battery b;
    b.percent = charge.percent;
    b.state = charge.state == u"Discharging" ? Discharging : charge.state == u"Charging" ? Charging : charge.state == u"Full" ? Full : Idle;
    double now = 0, full = 0, rate = 0;
    for (const QString &d : dirs) {   // some batteries count in energy, others in charge; a PC's are of one kind
        const QString unit = QFile::exists(d + u"/energy_now"_s) ? u"/energy"_s : u"/charge"_s;
        now += Hardware::text(d + unit + u"_now"_s).toDouble();
        full += Hardware::text(d + unit + u"_full"_s).toDouble();
        rate += std::abs(Hardware::text(d + (unit == u"/energy" ? u"/power_now"_s : u"/current_now"_s)).toDouble());
    }
    if (rate > 0 && full > 0 && (b.state == Discharging || b.state == Charging))
        b.hours = (b.state == Discharging ? now : std::max(0.0, full - now)) / rate;
    return b;
}

void SleepBlockers::ask()
{
    const QDBusConnection bus = QDBusConnection::systemBus();
    if (m_asking || !bus.isConnected())
        return;
    m_asking = true;
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(u"org.freedesktop.login1"_s, u"/org/freedesktop/login1"_s,
                                                                                       u"org.freedesktop.login1.Manager"_s, u"ListInhibitors"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_asking = false;
        const QDBusMessage reply = w->reply();
        if (w->isError() || reply.signature() != u"a(ssssuu)")
            return;
        QHash<qint64, QString> found;
        const QDBusArgument list = reply.arguments().constFirst().value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            QString what, who, why, mode;
            uint uid = 0, pid = 0;
            list.beginStructure();
            list >> what >> who >> why >> mode >> uid >> pid;
            list.endStructure();
            const QStringList blocks = what.split(u':');
            if (mode.startsWith(u"block") && (blocks.contains(u"sleep") || blocks.contains(u"idle")))   // "delay" only asks for a moment
                found.insert(pid, why.isEmpty() ? who : why);
        }
        list.endArray();
        if (m_known && found == m_blockers)
            return;
        m_known = true;
        m_blockers = found;
        Q_EMIT changed();
    });
}
