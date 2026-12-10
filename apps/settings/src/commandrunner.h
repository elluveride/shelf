#pragma once
#include <QObject>
#include <QPointer>
#include <QStringList>

#include <functional>

// Runs a system tool for a settings backend (balooctl6, lsblk, systemctl). The real runner uses QProcess with stdin
// on /dev/null (interactive CLIs would otherwise wait forever) and kills the process after `timeoutMs`; tests swap
// in a fake that records calls and answers from fixtures, so no test ever touches the real system.
class CommandRunner
{
public:
    // exitCode -1 = couldn't start or timed out
    using Done = std::function<void(int exitCode, const QString &stdOut)>;
    virtual ~CommandRunner() = default;
    // `done` runs only while `context` is alive
    virtual void run(const QString &program, const QStringList &args, int timeoutMs, QObject *context, Done done) = 0;
    virtual bool hasProgram(const QString &name) const = 0;

    static CommandRunner *system();   // process-wide QProcess runner
};

// Tools found in the standard system dirs (not $PATH, which can list slow network mounts). Shared by runners.
bool shelfHasSystemProgram(const QString &name);
