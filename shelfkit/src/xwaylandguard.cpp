#include "xwaylandguard.h"

#include <QDir>
#include <QFile>

#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{
struct Fd {
    int fd = -1;
    ~Fd() { if (fd >= 0) ::close(fd); }
};

// path: a socket's file, or the name of an abstract one
bool connectTo(Fd &s, const QByteArray &path, bool abstract)
{
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (path.isEmpty() || path.size() + 1 >= qsizetype(sizeof a.sun_path))
        return false;
    std::memcpy(a.sun_path + (abstract ? 1 : 0), path.constData(), size_t(path.size()));
    s.fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    const socklen_t len = socklen_t(offsetof(sockaddr_un, sun_path) + size_t(path.size()) + 1);
    return s.fd >= 0 && ::connect(s.fd, reinterpret_cast<sockaddr *>(&a), len) == 0;
}

// Who opened this session's Wayland socket: KWin, or the wrapper that starts it
qint64 compositor()
{
    QByteArray path = qgetenv("WAYLAND_DISPLAY");
    if (path.isEmpty())
        path = "wayland-0";
    if (!path.startsWith('/'))
        path = qgetenv("XDG_RUNTIME_DIR") + '/' + path;
    Fd s;
    ucred c{};
    socklen_t len = sizeof c;
    if (!connectTo(s, path, false) || ::getsockopt(s.fd, SOL_SOCKET, SO_PEERCRED, &c, &len) != 0)
        return 0;
    return c.pid;
}

qint64 parentOf(qint64 pid)
{
    QFile f(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray stat = f.readAll();   // "pid (name) state parent": the name may hold anything
    return stat.mid(stat.lastIndexOf(')') + 2).split(' ').value(1).toLongLong();
}

QByteArray contents(qint64 pid, const char *file)
{
    QFile f(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1String(file)));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

ShelfKit::Xwayland::State stateOf(qint64 pid, int msecs)
{
    using enum ShelfKit::Xwayland::State;
    const QByteArray display = contents(pid, "cmdline").split('\0').value(1);   // Xwayland :1 -auth ...
    bool number = false;
    display.mid(1).toInt(&number);
    if (!display.startsWith(':') || !number)
        return None;
    const QByteArray name = "/tmp/.X11-unix/X" + display.mid(1);
    Fd file, abstract;
    int fd = -1;
    if (connectTo(abstract, name, true))
        fd = abstract.fd;
    else if (errno == EAGAIN)
        return Stuck;   // so many are waiting to be let in that there is no room for another
    else if (connectTo(file, name, false))
        fd = file.fd;
    else
        return errno == EAGAIN ? Stuck : None;
    // The greeting, without the password: it answers "no" to that, and that is an answer
    const char hello[12] = {'l', 0, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    if (::send(fd, hello, sizeof hello, MSG_NOSIGNAL) != ssize_t(sizeof hello))
        return None;
    pollfd p{fd, POLLIN, 0};
    const int r = ::poll(&p, 1, msecs);
    return r == 0 ? Stuck : r > 0 ? Answers : None;
}
}

qint64 ShelfKit::Xwayland::process()
{
    const qint64 root = compositor();
    if (root <= 1)
        return 0;
    qint64 found = 0;
    const QStringList all = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &d : all) {
        const qint64 pid = d.toLongLong();
        if (pid <= 1 || contents(pid, "comm") != "Xwayland\n")
            continue;
        qint64 up = parentOf(pid);
        if (contents(up, "comm") != "kwin_wayland\n")
            continue;
        for (int i = 0; i < 3 && up > 1 && up != root; ++i)
            up = parentOf(up);
        if (up != root)
            continue;   // another session's
        if (found)
            return 0;
        found = pid;
    }
    return found;
}

ShelfKit::Xwayland::State ShelfKit::Xwayland::state(int msecs)
{
    const qint64 pid = process();
    return pid ? stateOf(pid, msecs) : State::None;
}

bool ShelfKit::Xwayland::endIfStuck()
{
    const qint64 pid = process();
    if (!pid)
        return false;
    Fd p{int(::syscall(SYS_pidfd_open, pid_t(pid), 0))};   // stays this process, whatever happens meanwhile
    if (p.fd < 0 || process() != pid)
        return false;
    for (int i = 0; i < 2; ++i)
        if (stateOf(pid, 4000) != State::Stuck)
            return false;
    qWarning("Xwayland (%lld) doesn't answer: ending it, KWin starts a new one", static_cast<long long>(pid));
    return ::syscall(SYS_pidfd_send_signal, p.fd, SIGKILL, nullptr, 0) == 0;
}
