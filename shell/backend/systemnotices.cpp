#include "systemnotices.h"

#include "notifications.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

// ---------------------------------------------------------------- the banners
SystemNotices::SystemNotices(NotificationsModel *notes, QObject *parent) : QObject(parent), m_notes(notes)
{
    connect(notes, &NotificationsModel::actionInvoked, this, [this](uint id) {
        if (const QString pane = m_panes.value(id); !pane.isEmpty())
            Q_EMIT openPane(pane);
    });
    connect(notes, &NotificationsModel::notificationClosed, this, [this](uint id) {
        m_panes.remove(id);
        m_ids.removeIf([id](const auto &it) { return it.value() == id; });
    });
}

void SystemNotices::post(const QString &kind, const QString &title, const QString &body, const QString &pane, const QString &button, bool stays)
{
    QStringList actions{u"default"_s, tr("Open")};
    if (!button.isEmpty())
        actions << u"manage"_s << button;
    const uint id = m_notes->notify(tr("System Settings"), m_ids.value(kind), u"org.shelf.settings"_s, title, body.toHtmlEscaped(), actions,
                                    {{u"desktop-entry"_s, u"org.shelf.settings"_s}}, stays ? 0 : -1);
    m_ids.insert(kind, id);
    m_panes.insert(id, pane);
}

void SystemNotices::withdraw(const QString &kind)
{
    if (const uint id = m_ids.value(kind))
        m_notes->close(id, 3);
}

void SystemNotices::diskAlmostFull()
{
    post(u"disk"_s, tr("Your disk is almost full"), tr("Save space by optimizing storage."),
         u"general/storage"_s, tr("Manage…"), true);
}
void SystemNotices::diskFine() { withdraw(u"disk"_s); }

void SystemNotices::lowBattery()
{
    post(u"battery"_s, tr("Low Battery"), tr("Your computer will sleep soon unless plugged into a power outlet."), u"battery"_s, {}, true);
}
void SystemNotices::batteryFine() { withdraw(u"battery"_s); }

QString SystemNotices::backgroundText(const QStringList &names)
{
    const QString end = u' ' + tr("You can manage this in Login Items Settings.");
    if (names.size() == 1)
        return tr("“%1” is an item that can run in the background.").arg(names.first()) + end;
    if (names.size() == 2)
        return tr("“%1” and “%2” are items that can run in the background.").arg(names.at(0), names.at(1)) + end;
    return tr("“%1” and %2 others are items that can run in the background.").arg(names.value(0)).arg(names.size() - 1) + end;
}

void SystemNotices::backgroundItems(const QStringList &names)
{
    if (!names.isEmpty())
        post(u"background"_s, tr("Background Items Added"), backgroundText(names), u"general/login"_s, {}, false);
}

// ---------------------------------------------------------------- disk
namespace
{
constexpr int Slow = 5 * 60 * 1000, Close = 60 * 1000;
constexpr qint64 AgainSecs = 24 * 3600;
}

DiskWatch::DiskWatch(const QString &stateFile, Measure measure, QObject *parent)
    : QObject(parent), m_state(stateFile, QSettings::IniFormat), m_measure(std::move(measure))
{
    m_timer.setTimerType(Qt::VeryCoarseTimer);
    m_timer.setInterval(Slow);
    connect(&m_timer, &QTimer::timeout, this, qOverload<>(&DiskWatch::look));
    m_timer.start();
}

QList<DiskSpace::Space> DiskWatch::disks()
{
    // tests: "size available" in a file stands in for the disk
    if (const QString fake = qEnvironmentVariable("SHELF_DEV_DISK"); !fake.isEmpty() && qEnvironmentVariableIntValue("SHELF_DEV_INPUT") == 1) {
        QFile f(fake);
        const QByteArrayList v = f.open(QIODevice::ReadOnly) ? f.readAll().simplified().split(' ') : QByteArrayList();
        return {{u"fake"_s, v.value(0).toULongLong(), v.value(1).toULongLong(), v.size() == 2}};
    }
    QFile mounts(u"/proc/self/mountinfo"_s);
    const QByteArray info = mounts.open(QIODevice::ReadOnly) ? mounts.readAll() : QByteArray();
    QList<DiskSpace::Space> out;
    for (const QString &path : {u"/"_s, QDir::homePath()}) {
        if (!DiskSpace::isLocal(info, path))
            continue;
        const DiskSpace::Space s = DiskSpace::measure(path);
        if (s.valid && std::none_of(out.cbegin(), out.cend(), [&s](const DiskSpace::Space &o) { return o.id == s.id; }))
            out << s;
    }
    return out;
}

void DiskWatch::look() { look(QDateTime::currentSecsSinceEpoch()); }

void DiskWatch::look(qint64 now)
{
    using DiskSpace::Level;
    bool say = false, near = false, recovered = false, anyLow = false;
    for (const DiskSpace::Space &s : m_measure()) {
        const Level l = DiskSpace::level(s);
        const QString key = u"disk-"_s + s.id;
        const int told = m_state.value(key + u"/level"_s, 0).toInt();
        const qint64 when = m_state.value(key + u"/told"_s, 0).toLongLong();
        DiskSpace::Space half = s;   // with half the room it would be low: look more often
        half.available /= 2;
        near = near || DiskSpace::level(half) != Level::Fine;
        if (l == Level::Fine) {
            DiskSpace::Space lessRoom = s;   // a fifth more than the limit, or a file that comes and goes brings the banner each time
            lessRoom.available = s.available / 6 * 5;
            if (told && DiskSpace::level(lessRoom) == Level::Fine) {
                m_state.remove(key);
                recovered = true;
            } else {
                anyLow = anyLow || told;
            }
            continue;
        }
        anyLow = true;
        if (int(l) > told || now - when >= AgainSecs || when > now) {
            m_state.setValue(key + u"/level"_s, std::max(int(l), told));
            m_state.setValue(key + u"/told"_s, now);
            say = true;
        }
    }
    m_timer.setInterval(near ? Close : Slow);
    if (say)
        Q_EMIT almostFull();
    else if (recovered && !anyLow)
        Q_EMIT fine();
}

// ---------------------------------------------------------------- battery
namespace
{
const QString Service = u"org.freedesktop.UPower"_s, Device = u"/org/freedesktop/UPower/devices/DisplayDevice"_s;
const QString DeviceIface = u"org.freedesktop.UPower.Device"_s, Props = u"org.freedesktop.DBus.Properties"_s;
constexpr double LowPercent = 10, FinePercent = 15;
constexpr uint Discharging = 2, Battery = 2;
}

BatteryWatch::BatteryWatch(QDBusConnection bus, QObject *parent) : QObject(parent), m_bus(std::move(bus))
{
    if (!m_bus.isConnected())
        return;
    auto *owner = new QDBusServiceWatcher(Service, m_bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(owner, &QDBusServiceWatcher::serviceRegistered, this, &BatteryWatch::ask);
    ask();
}

void BatteryWatch::ask()
{
    QDBusMessage m = QDBusMessage::createMethodCall(Service, Device, Props, u"GetAll"_s);
    m << DeviceIface;
    m.setAutoStartService(false);   // the power manager starts it; the watcher above hears of it
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        if (r.isError())
            return;
        const QVariantMap p = r.value();
        if (p.value(u"Type"_s).toUInt() != Battery || !p.value(u"IsPresent"_s).toBool())
            return;
        if (!m_watching)
            m_watching = m_bus.connect(Service, Device, Props, u"PropertiesChanged"_s, this, SLOT(propertiesChanged(QString,QVariantMap,QStringList)));
        take(p);
    });
}

void BatteryWatch::propertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &)
{
    if (iface == DeviceIface)
        take(changed);
}

void BatteryWatch::take(const QVariantMap &p)
{
    m_percent = p.value(u"Percentage"_s, m_percent).toDouble();
    m_state = p.value(u"State"_s, m_state).toUInt();
    if (m_state == Discharging && m_percent <= LowPercent) {
        if (!std::exchange(m_said, true))
            Q_EMIT low();
    } else if (m_said && (m_state != Discharging || m_percent >= FinePercent)) {
        m_said = false;
        Q_EMIT fine();
    }
}
