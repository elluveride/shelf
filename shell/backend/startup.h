#pragma once
#include <QElapsedTimer>
#include <QList>
#include <QPointer>
#include <QTimer>

#include <functional>

// The order of a start: the login splash goes when the desktop, menu bar and Dock are on screen. What neither of them shows
// waits until then instead of standing in the way of their first frames.
namespace Startup
{
inline bool traced() { static const bool on = qEnvironmentVariableIsSet("SHELF_TRACE_STARTUP"); return on; }

struct Queue {
    bool waiting = false;   // set by main() for a real session; tests and --grab never wait
    QList<std::pair<QPointer<QObject>, std::function<void()>>> later;
};
inline Queue &queue() { static Queue q; return q; }

// runs fn and, with SHELF_TRACE_STARTUP=1, says how long the shell's main thread was busy with it
inline void timed(const char *what, const std::function<void()> &fn)
{
    QElapsedTimer t;
    t.start();
    fn();
    if (traced())
        qInfo("startup: %s took %lld ms", what, t.elapsed());
}

// after the first frames of all three; at once if they are already there
inline void later(QObject *context, const char *what, std::function<void()> fn)
{
    auto run = [what, fn = std::move(fn)] { timed(what, fn); };
    if (queue().waiting)
        queue().later.append({context, run});
    else
        QTimer::singleShot(0, context, run);
}

inline void shown()
{
    if (!queue().waiting)
        return;
    queue().waiting = false;
    for (const auto &[context, fn] : std::exchange(queue().later, {}))
        if (context)
            QTimer::singleShot(0, context, fn);   // one at a time: frames and clicks come in between
}

// call before the surfaces are made. A screen that never draws must not leave the shell without its shortcuts.
inline void expect(QObject *app, int limitMs)
{
    queue().waiting = true;
    QTimer::singleShot(limitMs, app, [] { shown(); });
}
}
