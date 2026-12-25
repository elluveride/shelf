#pragma once
#include <QProcess>

#include <sys/resource.h>

// Starts a program that outlives the shell. The shell may keep 4096 files open (shelf-shell.service), and children inherit that;
// but whoever still uses select() writes past its fd_set from the 1025th file on. So everybody else gets the usual limit
// back; programs that need more raise it themselves, as they do anywhere.
namespace Launch
{
inline void usualLimits()   // runs between fork and exec
{
    rlimit l;
    if (getrlimit(RLIMIT_NOFILE, &l) == 0 && l.rlim_cur > 1024) {
        l.rlim_cur = 1024;
        setrlimit(RLIMIT_NOFILE, &l);
    }
}
inline bool detached(const QString &program, const QStringList &args = {})
{
    QProcess p;
    p.setProgram(program);
    p.setArguments(args);
    p.setChildProcessModifier(usualLimits);
    return p.startDetached();
}
}
