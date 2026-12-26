#pragma once
#include <QByteArray>
#include <QByteArrayList>
#include <QList>

#include <cstdio>
#include <ctime>
#include <utility>

// One line in the journal for every login: how long after startshelf the shell was where. tools/dev/budgets.sh live puts it together
// with what sddm and systemd say. startshelf leaves the time it started in SHELF_LOGIN_AT (seconds since boot, as in /proc/uptime);
// a shell that is started again later in the session says nothing.
class LoginLog
{
public:
    static constexpr double LongestSecs = 60;

    static double now()
    {
        timespec t;
        clock_gettime(CLOCK_BOOTTIME, &t);
        return double(t.tv_sec) + double(t.tv_nsec) / 1e9;
    }
    // before anything that takes time
    explicit LoginLog(const QByteArray &loginAt = qgetenv("SHELF_LOGIN_AT"), double at = now())
    {
        bool ok = false;
        const double began = loginAt.toDouble(&ok);
        if (!ok || at < began - 1 || at - began > LongestSecs)
            return;
        m_began = began;
        mark("shell started", at);
    }
    bool isLogin() const { return m_began >= 0; }
    void mark(const char *what, double at = now())
    {
        if (isLogin())
            m_marks.append({what, qRound((at - m_began) * 1000)});
    }
    // the last mark is the desktop itself. Empty when this is no login or it has been said.
    QByteArray line(double at = now())
    {
        if (!isLogin())
            return {};
        QByteArrayList parts;
        for (const auto &[what, ms] : std::as_const(m_marks))
            parts << QByteArray(what) + ' ' + QByteArray::number(ms);
        const QByteArray r = "login: desktop after " + QByteArray::number(qRound((at - m_began) * 1000)) + " ms (" + parts.join(", ") + ')';
        m_began = -1;
        return r;
    }

private:
    double m_began = -1;
    QList<std::pair<const char *, int>> m_marks;
};
