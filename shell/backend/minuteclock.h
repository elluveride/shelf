#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>

// The time for everything that shows no seconds (menu bar clock, calendars): `now` changes when the minute does. One
// wakeup a minute for the whole shell instead of one a second per clock, and right after a resume or a clock change
// (timerfd on the wall clock; a QTimer sleeps through a suspend and would then be up to a minute late).
class MinuteClock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QDateTime now READ now NOTIFY nowChanged)

public:
    explicit MinuteClock(QObject *parent = nullptr);
    ~MinuteClock() override;
    QDateTime now() const { return m_now; }
    // seconds since the epoch at which the minute after `now` starts
    static qint64 nextMinute(qint64 now) { return (now / 60 + 1) * 60; }

Q_SIGNALS:
    void nowChanged();

private:
    void arm();
    int m_fd = -1;
    QDateTime m_now;
};
