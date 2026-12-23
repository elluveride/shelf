#include "minuteclock.h"

#include <QSocketNotifier>

#include <sys/timerfd.h>
#include <unistd.h>

WallClock::WallClock(int periodSeconds, bool running, QObject *parent)
    : QObject(parent), m_period(periodSeconds), m_now(QDateTime::currentDateTime())
{
    m_fd = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
    if (m_fd < 0)
        return;
    auto *n = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(n, &QSocketNotifier::activated, this, [this] {
        quint64 fired;
        // ECANCELED = the wall clock was set: readable too, and the time to show changed
        [[maybe_unused]] const ssize_t r = ::read(m_fd, &fired, sizeof fired);
        if (!m_running)
            return;
        m_now = QDateTime::currentDateTime();
        arm();
        Q_EMIT nowChanged();
    });
    if (running)
        setTicking(true);
}

WallClock::~WallClock()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

void WallClock::setTicking(bool on)
{
    m_running = on;
    if (on) {
        m_now = QDateTime::currentDateTime();
        arm();
        Q_EMIT nowChanged();
    } else if (m_fd >= 0) {
        const itimerspec off{};
        timerfd_settime(m_fd, 0, &off, nullptr);
    }
}

void WallClock::arm()
{
    if (m_fd < 0)
        return;
    itimerspec t{};
    t.it_value.tv_sec = next(QDateTime::currentSecsSinceEpoch(), m_period);
    timerfd_settime(m_fd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &t, nullptr);
}
