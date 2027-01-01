#include "samplereport.h"

#include "proc_metrics.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <csignal>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace am {

static QByteArray slurp(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static std::optional<ProcMetrics> statOf(const QString &dir) { return parseProcStat(slurp(dir + u"/stat"_s), 1); }

ProcessSample sampleProcess(qint64 pid, quint64 startTicks, int ms, int everyMs, const std::atomic<bool> &cancel, const QString &proc)
{
    struct Seen { ThreadSample t; quint64 user0{}, system0{}; };
    QHash<qint64, Seen> seen;
    const QString dir = proc + u'/' + QString::number(pid);
    ProcessSample out;
    QElapsedTimer clock;
    clock.start();
    while (true) {
        if (cancel) { out.end = ProcessSample::End::Cancelled; break; }
        const auto whole = statOf(dir);
        if (!whole || whole->state == 'Z' || (startTicks && whole->startTicks != startTicks)) { out.end = ProcessSample::End::Exited; break; }
        ++out.looks;
        for (const QString &tid : QDir(dir + u"/task"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString task = dir + u"/task/"_s + tid;
            const auto m = statOf(task);
            if (!m)   // it has just ended
                continue;
            const bool first = !seen.contains(tid.toLongLong());
            Seen &s = seen[tid.toLongLong()];
            if (first) {
                s.t.tid = tid.toLongLong();
                s.user0 = m->utime;
                s.system0 = m->stime;
            }
            s.t.name = QString::fromUtf8(m->comm);
            ++s.t.looks;
            s.t.userTicks = m->utime - s.user0;
            s.t.systemTicks = m->stime - s.system0;
            if (m->state == 'R') {
                ++s.t.running;
                continue;
            }
            s.t.disk += m->state == 'D';
            s.t.stopped += m->state == 'T' || m->state == 't';
            ++s.t.waits[slurp(task + u"/wchan"_s)];
        }
        if (clock.elapsed() + everyMs > ms) break;
        QThread::msleep(ulong(everyMs));
    }
    out.seconds = clock.elapsed() / 1000.0;
    for (const Seen &s : std::as_const(seen)) out.threads << s.t;
    std::ranges::sort(out.threads, [](const ThreadSample &a, const ThreadSample &b) {
        const auto key = [](const ThreadSample &t) { return std::tuple(-qint64(t.userTicks + t.systemTicks), -t.running, t.tid); };
        return key(a) < key(b);
    });
    return out;
}

QString waitInWords(const QByteArray &function)
{
    // the compiler's copies: "poll_schedule_timeout.constprop.0"
    const QByteArray f = function.left(function.indexOf('.') < 0 ? function.size() : function.indexOf('.'));
    static const QList<std::pair<QByteArray, QString>> known{
        {"poll_schedule_timeout", u"for events, a timer or other programs"_s}, {"do_epoll_wait", u"for events, a timer or other programs"_s},
        {"ep_poll", u"for events, a timer or other programs"_s}, {"do_sys_poll", u"for events, a timer or other programs"_s},
        {"io_cqring_wait", u"for reading or writing it has asked for"_s},
        {"futex", u"for another of its threads"_s}, {"do_wait", u"for a program it has started to end"_s},
        {"hrtimer_nanosleep", u"for a set time to pass"_s}, {"do_nanosleep", u"for a set time to pass"_s},
        {"anon_pipe", u"for another program (pipe)"_s}, {"pipe_", u"for another program (pipe)"_s},
        {"unix_", u"for another program (socket)"_s}, {"__skb_wait", u"for the network or another program"_s},
        {"sk_", u"for the network"_s}, {"tcp_", u"for the network"_s}, {"inet_", u"for the network"_s},
        {"n_tty", u"for typing in its terminal"_s}, {"wait_woken", u"for the network or typing in its terminal"_s},
        {"folio_wait", u"for the disk"_s}, {"io_schedule", u"for the disk"_s}, {"blk_", u"for the disk"_s}, {"jbd2", u"for the disk"_s},
        {"btrfs", u"for the disk"_s}, {"nfs", u"for a file server"_s}, {"fuse", u"for a file system in another program"_s},
        {"do_sigtimedwait", u"for a signal"_s}, {"sigsuspend", u"for a signal"_s}, {"do_signal_stop", u"to be continued: it was stopped"_s}, {"ptrace_stop", u"for the debugger that holds it"_s},
        {"inotify", u"for a file to change"_s}, {"worker_thread", u"for work from the kernel"_s}, {"kthread", u"for work from the kernel"_s}, {"smpboot", u"for work from the kernel"_s}};
    for (const auto &[begin, words] : known)
        if (f.startsWith(begin)) return words;
    return {};
}

// eu-stack attaches with ptrace and stops the process for that moment. A tool killed half way could leave it stopped
CallStacks callStacks(qint64 pid, quint64 startTicks, const QString &tool)
{
    const QString program = QStandardPaths::findExecutable(tool);
    if (program.isEmpty()) return {{}, u"They need the program eu-stack (package elfutils), which isn\u2019t installed."_s};
    const QString dir = u"/proc/"_s + QString::number(pid);
    const auto before = statOf(dir);
    if (!before || before->startTicks != startTicks) return {{}, u"The process has quit."_s};
    const bool wasStopped = before->state == 'T' || before->state == 't';
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(u"DEBUGINFOD_URLS"_s);   // Arch sets it: the names of functions would be fetched from a server
    env.insert(u"LC_ALL"_s, u"C.UTF-8"_s);
    p.setProcessEnvironment(env);
    p.start(program, {u"-p"_s, QString::number(pid)});
    const bool done = p.waitForFinished(15000);
    if (!done) {
        p.kill();
        p.waitForFinished(2000);
        if (const auto now = statOf(dir); now && !wasStopped && now->startTicks == startTicks && now->state == 'T') ::kill(pid_t(pid), SIGCONT);
        return {{}, u"eu-stack took too long and was ended."_s};
    }
    const QString out = QString::fromUtf8(p.readAllStandardOutput()).trimmed(), err = QString::fromUtf8(p.readAllStandardError());
    if (out.contains(u"#0"_s)) return {out, {}};
    if (err.contains(u"not permitted"_s)) {
        const int scope = slurp(u"/proc/sys/kernel/yama/ptrace_scope"_s).trimmed().toInt();
        return {{}, before && scope > 0 ? u"This system lets no program look into another one without the administrator\u2019s rights (kernel.yama.ptrace_scope is %1)."_s.arg(scope)
                                        : u"The process belongs to someone else, or doesn\u2019t let others look into it."_s};
    }
    return {{}, u"eu-stack could not read them."_s};
}

QString sampleReport(const QString &name, qint64 pid, const ProcessSample &s, const CallStacks &stacks)
{
    QStringList out;
    const double tick = 1.0 / double(std::max(1L, ::sysconf(_SC_CLK_TCK)));
    const auto percent = [](double part, double of) { return of > 0 ? 100 * part / of : 0.0; };
    const auto number = [](double v) { return QString::number(v, 'f', 1); };
    out << u"Sample of %1 (process %2)"_s.arg(name).arg(pid) << QDateTime::currentDateTime().toString(u"d MMMM yyyy, HH:mm:ss"_s)
        << u"Looked at %1 times in %2 seconds"_s.arg(s.looks).arg(number(s.seconds)) << QString();
    if (s.end == ProcessSample::End::Exited) out << (s.looks ? u"It quit while it was looked at."_s : u"It has quit."_s) << QString();
    if (s.threads.isEmpty()) return out.join(u'\n');

    // in one sentence
    quint64 user = 0, system = 0;
    qsizetype busy = 0, stopped = 0, disk = 0;
    for (const ThreadSample &t : s.threads) {
        user += t.userTicks;
        system += t.systemTicks;
        busy += percent(double(t.userTicks + t.systemTicks) * tick, s.seconds) >= 1 || t.running > 1;
        stopped += t.stopped == t.looks;
        disk += t.disk * 2 > t.looks;
    }
    const double cpu = percent(double(user + system) * tick, s.seconds);
    const qsizetype all = s.threads.size();
    const QString threads = all == 1 ? u"Its one thread"_s : u"%1 of its %2 threads"_s.arg(busy).arg(all);
    if (stopped == all) out << u"It is stopped and does nothing until it is continued (signal SIGCONT)."_s;
    else if (!busy) out << (all == 1 ? u"It was idle: its one thread waited the whole time."_s : u"It was idle: all of its %1 threads waited nearly the whole time."_s.arg(all));
    else out << u"%1 worked. Together they used %2 % of one processor core, %3 % of that in the kernel."_s
                    .arg(all == 1 ? threads : threads, number(cpu), QString::number(percent(double(system), double(user + system)), 'f', 0));
    if (disk) out << (disk == 1 ? u"One thread spent most of the time waiting for the disk."_s : u"%1 threads spent most of the time waiting for the disk."_s.arg(disk));
    out << QString() << u"THREADS, THE BUSIEST FIRST"_s;
    for (const ThreadSample &t : s.threads) {
        out << QString() << u"%1  (thread %2)"_s.arg(t.name).arg(t.tid);
        const double own = percent(double(t.userTicks + t.systemTicks) * tick, s.seconds);
        out << u"    worked %1 % of the looks, %2 % of a core"_s.arg(number(percent(t.running, t.looks)), number(own));
        QList<std::pair<QByteArray, int>> waits;
        for (auto i = t.waits.cbegin(); i != t.waits.cend(); ++i) waits << std::pair(i.key(), i.value());
        std::ranges::sort(waits, [](const auto &a, const auto &b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
        for (const auto &[where, n] : waits) {
            const QString words = waitInWords(where);
            const bool named = !where.isEmpty() && where != "0";   // "0": not ours to know, or it was just waking up
            out << u"    waited %1 %2%3"_s.arg(number(percent(n, t.looks)) + u" %"_s, words.isEmpty() ? named ? u"in the kernel"_s : u"(the kernel doesn\u2019t say for what)"_s : words,
                                              named ? u"  ["_s + QString::fromLatin1(where) + u']' : QString());
        }
    }
    out << QString() << u"CALL STACKS"_s << QString() << (stacks.text.isEmpty() ? u"Not shown. "_s + stacks.why : stacks.text);
    return out.join(u'\n') + u'\n';
}

} // namespace am
