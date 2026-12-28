// Dev only, preloaded like stallwatch: when each window of a Qt Quick program hands a frame over (CLOCK_MONOTONIC, ns), into
// FRAMEWATCH_LOG, one line each: <ns> <window title>. tools/dev/sound-timing.py and finder-columns.py read it.
#include <QCoreApplication>
#include <QEvent>
#include <QQuickWindow>

#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <mutex>
#include <unistd.h>

namespace
{
int g_log = -1;
qint64 now()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return qint64(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}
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
    if (!getenv("STALLWATCH_LOG"))
        unsetenv("LD_PRELOAD");
    qApp->installEventFilter(new Watch(qApp));
}
}
Q_COREAPP_STARTUP_FUNCTION(begin)
