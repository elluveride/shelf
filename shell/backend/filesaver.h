#pragma once
#include <QByteArray>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSaveFile>
#include <QSettings>
#include <QString>
#include <QThread>
#include <QWaitCondition>

#include <csignal>
#include <cstdlib>
#include <functional>
#include <list>
#include <thread>

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

// Saving a file safely ends in fdatasync, and on a disk that is busy with something else (a build, a big copy) that takes seconds.
// On the shell's main thread the menu bar, the Dock and the red buttons then stand still for as long, and not even SIGKILL ends
// it: a new shell can't take over. So main() calls start(), and from then on one thread does the writing, in order.
// Without start() (tests, the apps that share these classes) everything is written at once, as before.
//
// A job saves whatever still has to be saved in its file and says whether that worked. One that failed (a full disk) is tried again
// every RetryMs and once more at the end; until then the change counts here, as if it were saved.
namespace FileSaver
{
using Job = std::function<bool()>;
inline constexpr int EndMs = 10000;   // how long the end of the process waits for the disk (shelf-shell.service allows 15 s)
struct State {
    QMutex mutex;
    QWaitCondition work, idle;
    std::list<Job> jobs, failed;
    struct Content { QByteArray bytes; quint64 number; };
    QHash<QString, Content> unwritten;   // file -> its newest content
    quint64 number = 0;
    int retryMs = 30000;
    bool running = false, busy = false;
};
inline State &state() { static auto *s = new State; return *s; }   // never deleted: the thread outlives main()

// before the process ends; false: the disk still isn't done
inline bool flush(int ms)
{
    State &s = state();
    const QMutexLocker lock(&s.mutex);
    if (!s.running)
        return true;
    s.jobs.splice(s.jobs.end(), s.failed);
    s.work.wakeAll();
    QDeadlineTimer end(ms);
    while (s.busy || !s.jobs.empty())
        if (!s.idle.wait(&s.mutex, end))
            return false;
    return true;
}

// systemd ends the shell with SIGTERM (a logout, an update): what waits is saved first. A thread of its own, since the main one
// may be busy; the handler does nothing but wake it. Programs the shell starts don't inherit it.
inline void saveOnTerm()
{
    static int ends[2] = {-1, -1};
    static pid_t self;
    if (self || pipe2(ends, O_CLOEXEC) != 0)
        return;
    self = getpid();
    std::thread([] {
        char c;
        while (::read(ends[0], &c, 1) != 1) {}
        flush(EndMs);
        _exit(0);
    }).detach();
    struct sigaction a {};
    a.sa_handler = [](int) {
        if (getpid() != self)   // a child that is still on its way to its own program
            _exit(1);
        const int e = errno;
        if (::write(ends[1], "", 1) < 0) {}
        errno = e;
    };
    a.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &a, nullptr);
}

inline void start()
{
    State &s = state();
    const QMutexLocker lock(&s.mutex);
    if (std::exchange(s.running, true))
        return;
    // Qt ends the process with exit() when the compositor is gone (a logout): what waits is still saved. QSettings' own globals
    // have to be older than this handler, or they would be gone before it runs.
    QSettings(QStringLiteral("/nonexistent/shelf"), QSettings::IniFormat).allKeys();
    static const int once = std::atexit([] { flush(EndMs); });
    Q_UNUSED(once)
    std::thread([&s] {
        QMutexLocker lock(&s.mutex);
        for (;;) {
            while (s.jobs.empty()) {
                s.busy = false;
                s.idle.wakeAll();
                if (s.failed.empty())
                    s.work.wait(&s.mutex);
                else if (!s.work.wait(&s.mutex, QDeadlineTimer(s.retryMs)))
                    s.jobs.splice(s.jobs.end(), s.failed);
            }
            s.busy = true;
            Job job = std::move(s.jobs.front());
            s.jobs.pop_front();
            lock.unlock();
            const bool saved = job();
            lock.relock();
            if (!saved)
                s.failed.push_back(std::move(job));
        }
    }).detach();
    saveOnTerm();
}

// Saves what waits; from then on everything is written at once again. false: the disk doesn't answer, and the thread still has it.
inline bool stop(int ms)
{
    if (!flush(ms))
        return false;
    const QMutexLocker lock(&state().mutex);
    state().running = false;
    return true;
}

inline bool running()
{
    const QMutexLocker lock(&state().mutex);
    return state().running;
}

inline bool run(Job job)
{
    State &s = state();
    {
        const QMutexLocker lock(&s.mutex);
        if (s.running) {
            s.jobs.splice(s.jobs.end(), s.failed);   // first, so that nothing old is written after something new
            s.jobs.push_back(std::move(job));
            s.work.wakeAll();
            return true;
        }
    }
    return job();
}

// One program at a time saves in this folder. QSettings has a lock file of its own, but Qt 6.12.1's now and then lets two programs in
// within a fraction of a millisecond, and the later one then writes over what the first has just saved (tst_filesaver's
// twoProcessesAtTheSameTime lost a key in one run of thirty). The kernel's lock on the folder leaves nothing behind when a
// program is killed. Whoever can't have it within ten seconds saves without it.
class OneAtATime
{
public:
    explicit OneAtATime(const QString &file)
        : m_fd(::open(QFile::encodeName(QFileInfo(file).absolutePath()).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC))
    {
        QDeadlineTimer end(EndMs);
        while (m_fd >= 0 && flock(m_fd, LOCK_EX | LOCK_NB) != 0 && (errno == EWOULDBLOCK || errno == EINTR) && !end.hasExpired())
            QThread::usleep(500);
    }
    ~OneAtATime()
    {
        if (m_fd >= 0)
            ::close(m_fd);
    }
    Q_DISABLE_COPY_MOVE(OneAtATime)

private:
    int m_fd;
};

inline bool writeNow(const QString &file, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    return f.open(QIODevice::WriteOnly) && f.write(content) == content.size() && f.commit();
}

// false: it couldn't be written (only known when written at once)
inline bool write(const QString &file, const QByteArray &content)
{
    State &s = state();
    if (!running())
        return writeNow(file, content);
    {
        const QMutexLocker lock(&s.mutex);
        s.unwritten.insert(file, {content, ++s.number});
    }
    return run([&s, file] {
        State::Content c;
        {
            const QMutexLocker lock(&s.mutex);
            const auto it = s.unwritten.constFind(file);
            if (it == s.unwritten.cend())
                return true;   // a job before this one had the newest already
            c = *it;
        }
        const bool saved = writeNow(file, c.bytes);
        if (!saved)
            qWarning("can't save %s", qPrintable(file));
        const QMutexLocker lock(&s.mutex);
        if (const auto it = s.unwritten.constFind(file); saved && it != s.unwritten.cend() && it->number == c.number)
            s.unwritten.erase(it);
        return saved;
    });
}

// what the file holds, or will hold in a moment
inline QByteArray read(const QString &file)
{
    {
        const QMutexLocker lock(&state().mutex);
        if (const auto it = state().unwritten.constFind(file); it != state().unwritten.cend())
            return it->bytes;
    }
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}
