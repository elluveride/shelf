#pragma once
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSaveFile>
#include <QString>
#include <QWaitCondition>

#include <functional>
#include <list>
#include <thread>

// Saving a file safely ends in fdatasync, and on a disk that is busy with something else (a build, a big copy) that takes seconds.
// On the shell's main thread the menu bar, the Dock and the red buttons then stand still for as long, and not even SIGKILL ends
// it: a new shell can't take over. So main() calls start(), and from then on one thread does the writing, in order.
// Without start() (tests, the apps that share these classes) everything is written at once, as before.
namespace FileSaver
{
struct State {
    QMutex mutex;
    QWaitCondition work, idle;
    std::list<std::function<void()>> jobs;
    QHash<QString, std::pair<QByteArray, int>> unwritten;   // file -> its newest content, how many writes of it wait
    bool running = false, busy = false;
};
inline State &state() { static auto *s = new State; return *s; }   // never deleted: the thread outlives main()

inline void start()
{
    State &s = state();
    const QMutexLocker lock(&s.mutex);
    if (std::exchange(s.running, true))
        return;
    std::thread([&s] {
        QMutexLocker lock(&s.mutex);
        for (;;) {
            while (s.jobs.empty()) {
                s.busy = false;
                s.idle.wakeAll();
                s.work.wait(&s.mutex);
            }
            s.busy = true;
            const auto job = std::move(s.jobs.front());
            s.jobs.pop_front();
            lock.unlock();
            job();
            lock.relock();
        }
    }).detach();
}

inline bool running()
{
    const QMutexLocker lock(&state().mutex);
    return state().running;
}

inline void run(std::function<void()> job)
{
    State &s = state();
    {
        const QMutexLocker lock(&s.mutex);
        if (s.running) {
            s.jobs.push_back(std::move(job));
            s.work.wakeAll();
            return;
        }
    }
    job();
}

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
        auto &u = s.unwritten[file];
        u = {content, u.second + 1};
    }
    run([&s, file, content] {
        {
            const QMutexLocker lock(&s.mutex);
            if (auto it = s.unwritten.find(file); it->second > 1) {   // a newer one waits already
                --it->second;
                return;
            }
        }
        if (!writeNow(file, content))
            qWarning("can't save %s", qPrintable(file));
        const QMutexLocker lock(&s.mutex);
        if (auto it = s.unwritten.find(file); --it->second == 0)
            s.unwritten.erase(it);
    });
    return true;
}

// what the file holds, or will hold in a moment
inline QByteArray read(const QString &file)
{
    {
        const QMutexLocker lock(&state().mutex);
        if (const auto it = state().unwritten.constFind(file); it != state().unwritten.cend())
            return it->first;
    }
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// before the process ends; false: the disk still isn't done
inline bool flush(int ms)
{
    State &s = state();
    const QMutexLocker lock(&s.mutex);
    QDeadlineTimer end(ms);
    while (s.running && (s.busy || !s.jobs.empty()))
        if (!s.idle.wait(&s.mutex, end))
            return false;
    return true;
}
}
