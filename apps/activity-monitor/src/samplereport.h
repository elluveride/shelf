// View > Sample Process: what every thread of a process does for three seconds, in words. Read from /proc, which needs no rights and
// doesn't stop the process. Its functions (call stacks) come from eu-stack (elfutils), and only where the system lets one program look
// into another without root; on Arch it doesn't (kernel.yama.ptrace_scope = 1), and the report says so.
#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include <atomic>

namespace am {

struct ThreadSample {
    qint64 tid{};
    QString name;
    int looks{}, running{}, disk{}, stopped{};   // the rest of the looks it waited
    quint64 userTicks{}, systemTicks{};
    QHash<QByteArray, int> waits;                // the kernel's function it slept in -> looks
};

struct ProcessSample {
    enum class End { Complete, Exited, Cancelled };
    End end = End::Complete;
    double seconds{};
    int looks{};
    QList<ThreadSample> threads;   // the busiest first
};

// Blocks for `ms`: for a thread of its own. startTicks: only this process, not a later one with its pid
ProcessSample sampleProcess(qint64 pid, quint64 startTicks, int ms, int everyMs, const std::atomic<bool> &cancel, const QString &proc = QStringLiteral("/proc"));

QString waitInWords(const QByteArray &kernelFunction);   // "for events, a timer or other programs"; "" = nothing known about it

struct CallStacks {
    QString text;      // empty: `why` says what was in the way
    QString why;
};
CallStacks callStacks(qint64 pid, quint64 startTicks, const QString &tool = QStringLiteral("eu-stack"));

QString sampleReport(const QString &name, qint64 pid, const ProcessSample &sample, const CallStacks &stacks);

} // namespace am
