#include "processcontrol.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <unistd.h>

namespace am {

bool quitProcess(qint64 pid, QuitMode mode, QString *error)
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
    if (::kill(pid_t(pid), mode == QuitMode::ForceQuit ? SIGKILL : SIGTERM) != 0)
        return fail(QString::fromLocal8Bit(std::strerror(errno)));
    return true;
}

} // namespace am
