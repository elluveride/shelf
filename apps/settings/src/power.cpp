#include "power.h"
#include "commandrunner.h"
#include "kdeconfig.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

static void notifyDaemon(const QString &which)
{
    auto bus = QDBusConnection::sessionBus();
    if (which == u"screensaver")
        bus.asyncCall(QDBusMessage::createMethodCall(u"org.freedesktop.ScreenSaver"_s, u"/ScreenSaver"_s,
                                                     u"org.kde.screensaver"_s, u"configure"_s), 2000);
    else if (which == u"powerdevil")
        bus.asyncCall(QDBusMessage::createMethodCall(u"org.kde.Solid.PowerManagement"_s, u"/org/kde/Solid/PowerManagement"_s,
                                                     u"org.kde.Solid.PowerManagement"_s, u"refreshStatus"_s), 2000);
}

PowerBackend::PowerBackend(QObject *parent)
    : PowerBackend(CommandRunner::system(), notifyDaemon, true, u"/sys/class/power_supply"_s, parent)
{
}

PowerBackend::PowerBackend(CommandRunner *runner, Notify notify, bool configNotify, const QString &powerSupplyDir, QObject *parent)
    : QObject(parent), m_runner(runner), m_notifyDaemon(std::move(notify)), m_configNotify(configNotify), m_powerSupply(powerSupplyDir)
{
    refresh();
}

PowerBackend *PowerBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new PowerBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

static bool truthy(const QString &v) { return v == u"true" || v == u"1"; }

int PowerBackend::screenSaverMinutes() const
{
    if (!truthy(KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"Autolock"_s, u"true"_s)))
        return 0;
    const double m = KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"Timeout"_s, u"5"_s).toDouble();
    return m > 0 ? int(std::lround(m)) : 5;
}

void PowerBackend::setScreenSaverMinutes(int minutes)
{
    minutes = std::clamp(minutes, 0, 24 * 60);
    if (minutes == screenSaverMinutes())
        return;
    if (minutes == 0) {
        KdeConfig::write(u"kscreenlockerrc"_s, u"Daemon"_s, u"Autolock"_s, false, m_configNotify);
    } else {
        KdeConfig::write(u"kscreenlockerrc"_s, u"Daemon"_s, u"Timeout"_s, minutes, m_configNotify);
        KdeConfig::write(u"kscreenlockerrc"_s, u"Daemon"_s, u"Autolock"_s, true, m_configNotify);
    }
    if (m_notifyDaemon)
        m_notifyDaemon(u"screensaver"_s);
    Q_EMIT changed();
}

int PowerBackend::displayOffMinutes() const
{
    if (!truthy(KdeConfig::read(u"powerdevilrc"_s, u"AC/Display"_s, u"TurnOffDisplayWhenIdle"_s, u"true"_s)))
        return 0;
    const int s = KdeConfig::read(u"powerdevilrc"_s, u"AC/Display"_s, u"TurnOffDisplayIdleTimeoutSec"_s, u"600"_s).toInt();
    return s > 0 ? std::max(1, int(std::lround(s / 60.0))) : 10;
}

void PowerBackend::setDisplayOffMinutes(int minutes)
{
    minutes = std::clamp(minutes, 0, 24 * 60);
    if (minutes == displayOffMinutes())
        return;
    if (minutes == 0) {
        KdeConfig::write(u"powerdevilrc"_s, u"AC/Display"_s, u"TurnOffDisplayWhenIdle"_s, false, m_configNotify);
    } else {
        KdeConfig::write(u"powerdevilrc"_s, u"AC/Display"_s, u"TurnOffDisplayIdleTimeoutSec"_s, minutes * 60, m_configNotify);
        KdeConfig::write(u"powerdevilrc"_s, u"AC/Display"_s, u"TurnOffDisplayWhenIdle"_s, true, m_configNotify);
    }
    if (m_notifyDaemon)
        m_notifyDaemon(u"powerdevil"_s);
    Q_EMIT changed();
}

int PowerBackend::passwordGraceSeconds() const
{
    if (!truthy(KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"RequirePassword"_s, u"true"_s)))
        return -1;
    const int g = KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"LockGrace"_s, u"5"_s).toInt();
    return std::max(0, g);
}

void PowerBackend::setPasswordGraceSeconds(int seconds)
{
    if (seconds == passwordGraceSeconds())
        return;
    if (seconds < 0) {
        KdeConfig::write(u"kscreenlockerrc"_s, u"Daemon"_s, u"RequirePassword"_s, false, m_configNotify);
    } else {
        KdeConfig::write(u"kscreenlockerrc"_s, u"Daemon"_s, u"LockGrace"_s, std::min(seconds, 86400), m_configNotify);
        KdeConfig::write(u"kscreenlockerrc"_s, u"Daemon"_s, u"RequirePassword"_s, true, m_configNotify);
    }
    if (m_notifyDaemon)
        m_notifyDaemon(u"screensaver"_s);
    Q_EMIT changed();
}

void PowerBackend::refresh()
{
    m_hasProfiles = m_runner && m_runner->hasProgram(u"powerprofilesctl"_s);
    if (m_hasProfiles && !m_busy) {
        m_busy = true;
        m_runner->run(u"powerprofilesctl"_s, {u"get"_s}, 4000, this, [this](int code, const QString &out) {
            m_busy = false;
            m_hasProfiles = code == 0;
            m_lowPower = code == 0 && out.trimmed() == u"power-saver";
            Q_EMIT changed();
        });
    }
    Q_EMIT changed();
}

void PowerBackend::setLowPowerMode(bool on)
{
    if (!m_hasProfiles || on == m_lowPower || m_busy)
        return;
    m_busy = true;
    m_runner->run(u"powerprofilesctl"_s, {u"set"_s, on ? u"power-saver"_s : u"balanced"_s}, 4000, this, [this](int, const QString &) {
        m_busy = false;
        refresh();
    });
}

static double readNumber(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    bool ok = false;
    const double v = f.readAll().trimmed().toDouble(&ok);
    return ok ? v : -1;
}

int PowerBackend::capacityOf(const QString &dir)
{
    for (const char *kind : {"energy", "charge"}) {
        const double full = readNumber(dir + u'/' + QLatin1String(kind) + u"_full"_s);
        const double design = readNumber(dir + u'/' + QLatin1String(kind) + u"_full_design"_s);
        if (full > 0 && design > 0)
            return int(std::lround(std::min(100.0, 100.0 * full / design)));
    }
    return -1;
}

int PowerBackend::maximumCapacity() const
{
    const QStringList bats = QDir(m_powerSupply).entryList({u"BAT*"_s}, QDir::Dirs | QDir::NoDotAndDotDot | QDir::System);
    for (const QString &b : bats) {
        const int c = capacityOf(m_powerSupply + u'/' + b);
        if (c >= 0)
            return c;
    }
    return -1;
}
