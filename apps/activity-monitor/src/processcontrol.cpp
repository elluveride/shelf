#include "processcontrol.h"

#include "proc_metrics.h"

#include <QFile>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/syscall.h>
#include <unistd.h>

namespace am {

bool sendSignal(qint64 pid, int signal, quint64 startTicks, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (pid <= 1)
        return fail(QStringLiteral("Refusing to signal PID %1.").arg(pid));
    if (pid == qint64(getpid()))
        return fail(QStringLiteral("Activity Monitor does not quit itself from the process list."));
    // the handle stays with this process, also if it ends now and its pid is given to another one
    const int handle = int(::syscall(SYS_pidfd_open, pid_t(pid), 0));
    if (handle < 0 && errno != ENOSYS)
        return fail(QString::fromLocal8Bit(std::strerror(errno)));
    struct Closer { int fd; ~Closer() { if (fd >= 0) ::close(fd); } } closer{handle};
    if (startTicks) {
        QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
        const auto now = stat.open(QIODevice::ReadOnly) ? parseProcStat(stat.readAll(), 1) : std::nullopt;
        if (!now || now->startTicks != startTicks)
            return fail(QStringLiteral("It has already quit."));
    }
    const long sent = handle >= 0 ? ::syscall(SYS_pidfd_send_signal, handle, signal, nullptr, 0) : ::kill(pid_t(pid), signal);
    if (sent != 0)
        return fail(QString::fromLocal8Bit(std::strerror(errno)));
    return true;
}

bool quitProcess(qint64 pid, QuitMode mode, QString *error, quint64 startTicks)
{
    return sendSignal(pid, mode == QuitMode::ForceQuit ? SIGKILL : SIGTERM, startTicks, error);
}

} // namespace am
