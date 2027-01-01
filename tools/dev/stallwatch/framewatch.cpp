// Dev only, preloaded like stallwatch: when each window of a Qt Quick program hands a frame over (CLOCK_MONOTONIC, ns), into
// FRAMEWATCH_LOG, one line each: <ns> <window title>. tools/dev/sound-timing.py and finder-columns.py read it.
// FRAMEWATCH_WORK=<file>: the processor time each frame cost, which doesn't depend on who draws the pixels or what else runs: <ns>
// <ns of the program's own thread since the frame before> <ns of the drawing thread until the scene graph has its copy>.
#include <QCoreApplication>
#include <QEvent>
#include <QQuickWindow>

#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <unistd.h>

namespace
{
int g_log = -1, g_work = -1;
pthread_t g_gui;
qint64 now()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return qint64(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}
qint64 cpu(clockid_t clock)
{
    timespec t{};
    clock_gettime(clock, &t);
    return qint64(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}
struct Work { qint64 gui = 0, sync = 0; };
class Watch : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Expose || e->type() == QEvent::PlatformSurface || e->type() == QEvent::Show)
            if (auto *w = qobject_cast<QQuickWindow *>(o); w && !w->property("_framewatch").toBool()) {
                w->setProperty("_framewatch", true);
                connect(w, &QQuickWindow::frameSwapped, w, [w] {
                    const QByteArray l = QByteArray::number(now()) + ' ' + w->title().toUtf8() + '\n';
                    if (write(g_log, l.constData(), l.size()) < 0) {}
                }, Qt::DirectConnection);
                if (g_work >= 0) {             // both on the drawing thread, while the program's own thread waits for it
                    auto work = std::make_shared<Work>();
                    connect(w, &QQuickWindow::beforeSynchronizing, w, [work] { work->sync = cpu(CLOCK_THREAD_CPUTIME_ID); }, Qt::DirectConnection);
                    connect(w, &QQuickWindow::afterSynchronizing, w, [work] {
                        clockid_t clock;
                        if (pthread_getcpuclockid(g_gui, &clock) != 0) return;
                        const qint64 gui = cpu(clock);
                        const QByteArray l = QByteArray::number(now()) + ' ' + QByteArray::number(gui - work->gui) + ' ' + QByteArray::number(cpu(CLOCK_THREAD_CPUTIME_ID) - work->sync) + '\n';
                        if (work->gui && write(g_work, l.constData(), l.size()) < 0) {}
                        work->gui = gui;
                    }, Qt::DirectConnection);
                }
            }
        return false;
    }
};
void begin()
{
    const char *log = getenv("FRAMEWATCH_LOG");
    if (!log)
        return;
    g_log = open(log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    g_gui = pthread_self();
    if (const char *work = getenv("FRAMEWATCH_WORK")) g_work = open(work, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (!getenv("STALLWATCH_LOG"))
        unsetenv("LD_PRELOAD");
    qApp->installEventFilter(new Watch(qApp));
}
}
Q_COREAPP_STARTUP_FUNCTION(begin)
