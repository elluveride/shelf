#include "minuteclock.h"

#include <QSocketNotifier>

#include <sys/timerfd.h>
#include <unistd.h>

MinuteClock::MinuteClock(QObject *parent)
    : QObject(parent), m_now(QDateTime::currentDateTime())
{
    m_fd = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
    if (m_fd < 0)
        return;
    auto *n = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(n, &QSocketNotifier::activated, this, [this] {
        quint64 fired;
        // ECANCELED = the wall clock was set: readable too, and the time to show changed
        [[maybe_unused]] const ssize_t r = ::read(m_fd, &fired, sizeof fired);
        m_now = QDateTime::currentDateTime();
        arm();
        Q_EMIT nowChanged();
    });
    arm();
}

MinuteClock::~MinuteClock()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

void MinuteClock::arm()
{
    itimerspec t{};
    t.it_value.tv_sec = nextMinute(QDateTime::currentSecsSinceEpoch());
    timerfd_settime(m_fd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &t, nullptr);
}
