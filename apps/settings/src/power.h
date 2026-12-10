#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

#include <functional>

class CommandRunner;

// Settings > Lock Screen and Battery: idle, password and power settings owned by KDE's daemons.
//  - "Start Screen Saver when inactive": kscreenlockerrc [Daemon] Autolock + Timeout (minutes). Shelf has no
//    screen saver; KDE's idle action is the lock screen, which is what starts. 0 = Never (Autolock=false).
//  - "Turn display off when inactive": powerdevilrc [AC][Display] TurnOffDisplayWhenIdle + TurnOffDisplayIdleTimeoutSec
//  - "Require password after screen saver begins or display is turned off": kscreenlockerrc [Daemon] RequirePassword
//    + LockGrace (seconds); -1 = Never (RequirePassword=false)
//  After a write the daemons are told to reload: org.freedesktop.ScreenSaver configure(), PowerDevil refreshStatus().
//  - Battery: Low Power Mode = power-profiles-daemon's power-saver profile (powerprofilesctl); battery health from
//    /sys/class/power_supply/BAT* (maximum capacity = full / design).
class PowerBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Power)
    QML_SINGLETON
    Q_PROPERTY(int screenSaverMinutes READ screenSaverMinutes NOTIFY changed)
    Q_PROPERTY(int displayOffMinutes READ displayOffMinutes NOTIFY changed)
    Q_PROPERTY(int passwordGraceSeconds READ passwordGraceSeconds NOTIFY changed)
    Q_PROPERTY(QVariantList screenSaverOptions READ screenSaverOptions CONSTANT)    // minutes, 0 = Never
    Q_PROPERTY(QVariantList displayOffOptions READ displayOffOptions CONSTANT)      // minutes, 0 = Never
    Q_PROPERTY(QVariantList passwordOptions READ passwordOptions CONSTANT)          // seconds, -1 = Never
    Q_PROPERTY(bool hasPowerProfiles READ hasPowerProfiles NOTIFY changed)
    Q_PROPERTY(bool lowPowerMode READ lowPowerMode NOTIFY changed)
    Q_PROPERTY(int maximumCapacity READ maximumCapacity NOTIFY changed)            // %, -1 = unknown

public:
    // notifyDaemon(which): "screensaver" | "powerdevil"
    using Notify = std::function<void(const QString &which)>;
    explicit PowerBackend(QObject *parent = nullptr);
    PowerBackend(CommandRunner *runner, Notify notify, bool configNotify, const QString &powerSupplyDir, QObject *parent);
    static PowerBackend *create(QQmlEngine *, QJSEngine *);

    static QVariantList screenSaverOptions() { return {0, 1, 2, 5, 10, 20, 30, 60}; }
    static QVariantList displayOffOptions() { return {0, 1, 2, 5, 10, 20, 30, 60, 180}; }
    static QVariantList passwordOptions() { return {0, 5, 60, 300, 900, 3600, 28800, -1}; }
    // maximum capacity % from a BAT* sysfs dir (energy_* or charge_*), -1 if unknown
    static int capacityOf(const QString &batteryDir);

    int screenSaverMinutes() const;
    int displayOffMinutes() const;
    int passwordGraceSeconds() const;
    bool hasPowerProfiles() const { return m_hasProfiles; }
    bool lowPowerMode() const { return m_lowPower; }
    int maximumCapacity() const;

    Q_INVOKABLE void setScreenSaverMinutes(int minutes);
    Q_INVOKABLE void setDisplayOffMinutes(int minutes);
    Q_INVOKABLE void setPasswordGraceSeconds(int seconds);
    Q_INVOKABLE void setLowPowerMode(bool on);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    CommandRunner *m_runner;
    Notify m_notifyDaemon;
    bool m_configNotify = true;
    QString m_powerSupply;
    bool m_hasProfiles = false;
    bool m_lowPower = false;
    bool m_busy = false;
};
