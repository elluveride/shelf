#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>

// `now`, kept by one timer on the wall clock (timerfd): right after a resume or a clock change too, where a QTimer would
// be late by as long as the computer slept.
class WallClock : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QDateTime now READ now NOTIFY nowChanged)
    QML_ANONYMOUS

public:
    ~WallClock() override;
    QDateTime now() const { return m_now; }
    // seconds since the epoch at which the period after `now` starts
    static qint64 next(qint64 now, int period) { return (now / period + 1) * period; }

Q_SIGNALS:
    void nowChanged();

protected:
    WallClock(int periodSeconds, bool running, QObject *parent);
    void setTicking(bool on);
    bool m_running = false;

private:
    void arm();
    const int m_period;
    int m_fd = -1;
    QDateTime m_now;
};

// Tells when the wall clock was set: after a login the computer's clock can still be hours off (Windows keeps it in local
// time), until the network puts it right. Whatever the shell stamped before is moved along, and schedules look again.
// Sleep isn't a jump: the boot clock went on too.
class ClockWatch : public QObject
{
    Q_OBJECT
public:
    explicit ClockWatch(QObject *parent = nullptr);
    ~ClockWatch() override;
    static constexpr qint64 SmallMs = 2000;   // the network's own fine tuning

Q_SIGNALS:
    void jumped(qint64 ms);   // > 0: the clock was behind

private:
    static qint64 offset();   // wall clock minus boot clock, ms
    void arm();
    int m_fd = -1;
    qint64 m_offset = 0;
};

// The time for everything that shows no seconds (menu bar clock, calendars): `now` changes when the minute does. One
// wakeup a minute for the whole shell instead of one a second per clock.
class MinuteClock : public WallClock
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit MinuteClock(QObject *parent = nullptr) : WallClock(60, true, parent) {}
    static qint64 nextMinute(qint64 now) { return next(now, 60); }
};

// The menu bar clock with "Display the time with seconds". Its timer isn't armed unless `running`, so it costs
// nothing while the option is off.
class SecondClock : public WallClock
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)

public:
    explicit SecondClock(QObject *parent = nullptr) : WallClock(1, false, parent) {}
    bool running() const { return m_running; }
    void setRunning(bool on)
    {
        if (on == m_running)
            return;
        setTicking(on);
        Q_EMIT runningChanged();
    }

Q_SIGNALS:
    void runningChanged();
};
