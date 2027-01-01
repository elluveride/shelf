// What a PC really knows about energy: its battery (/sys/class/power_supply), and which programs keep it from sleeping (logind's
// inhibitors). Linux has no energy figure per process that a user may read, so there is none here.
#pragma once

#include <QHash>
#include <QObject>
#include <QString>

#include <optional>

struct Battery {
    double percent = 0;
    enum State { Discharging, Charging, Full, Idle } state = Idle;   // Idle: plugged in and not charging
    std::optional<double> hours;   // until empty or full, at the present rate
    // All of the PC's batteries together; empty = it has none (a mouse's or a keyboard's doesn't count)
    static std::optional<Battery> read(const QString &sys = QStringLiteral("/sys"));
};

// The processes that block sleep: org.freedesktop.login1.Manager.ListInhibitors. Asked only while somebody looks.
class SleepBlockers : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    void ask();
    bool known() const { return m_known; }          // logind has answered
    const QHash<qint64, QString> &blockers() const { return m_blockers; }   // pid -> why

Q_SIGNALS:
    void changed();

private:
    bool m_known = false, m_asking = false;
    QHash<qint64, QString> m_blockers;
};
