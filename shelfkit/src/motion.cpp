// Frame pacing + frame-interval probe for every Shelf process (see motion.h).

#include "motion.h"

#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QMutex>
#include <QPointer>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

namespace ShelfKit
{

void configureAnimationDriver()
{
    if (!qEnvironmentVariableIsSet("QSG_USE_SIMPLE_ANIMATION_DRIVER"))
        qputenv("QSG_USE_SIMPLE_ANIMATION_DRIVER", "1");
}

namespace
{

// Runs when libshelfkit is loaded, i.e. before main() of every process linking it, so before the scene graph reads
// the variable (it does so once, when the first QQuickWindow's render loop is created).
void shelfkitEarlyInit() { configureAnimationDriver(); }
Q_CONSTRUCTOR_FUNCTION(shelfkitEarlyInit)

using Clock = std::chrono::steady_clock;

struct WindowFrames {
    QMutex lock;
    std::vector<qint64> ns;   // frameSwapped timestamps of the current burst (render thread appends)
};

class FrameProbe : public QObject
{
public:
    explicit FrameProbe(const QString &target) : QObject(qApp)
    {
        if (target != QLatin1String("1") && !target.isEmpty()) {
            m_file.setFileName(target);
            if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
                qWarning("frameprobe: can't open %s, logging instead", qPrintable(target));
        }
        const char *loop = qgetenv("QSG_RENDER_LOOP").isEmpty() ? "default(threaded)" : qgetenv("QSG_RENDER_LOOP").constData();
        emitLine(QStringLiteral("frameprobe: pid %1 render loop %2, animation driver %3")
                     .arg(QCoreApplication::applicationPid())
                     .arg(QString::fromLatin1(loop),
                          qgetenv("QSG_USE_SIMPLE_ANIMATION_DRIVER") == "1" ? QStringLiteral("elapsed-timer") : QStringLiteral("vsync(primary screen)")));
        connect(&m_scan, &QTimer::timeout, this, &FrameProbe::scan);
        m_scan.start(500);
        connect(&m_flush, &QTimer::timeout, this, &FrameProbe::flush);
        m_flush.start(50);
        QTimer::singleShot(0, this, [this] {
            const auto screens = QGuiApplication::screens();
            for (QScreen *s : screens)
                emitLine(QStringLiteral("frameprobe: screen %1 %2 Hz%3").arg(s->name()).arg(s->refreshRate(), 0, 'f', 2)
                             .arg(s == QGuiApplication::primaryScreen() ? QStringLiteral(" (primary)") : QString()));
        });
    }

private:
    void emitLine(const QString &line)
    {
        if (m_file.isOpen()) {
            m_file.write(line.toUtf8() + '\n');
            m_file.flush();
        } else {
            qInfo("%s", qPrintable(line));
        }
    }

    void scan()
    {
        const auto windows = QGuiApplication::topLevelWindows();
        for (QWindow *w : windows) {
            auto *qw = qobject_cast<QQuickWindow *>(w);
            if (!qw || m_frames.contains(qw))
                continue;
            auto frames = std::make_shared<WindowFrames>();
            m_frames.insert(qw, frames);
            connect(qw, &QQuickWindow::frameSwapped, qw, [frames] {
                const qint64 t = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
                QMutexLocker l(&frames->lock);
                frames->ns.push_back(t);
            }, Qt::DirectConnection);
            connect(qw, &QObject::destroyed, this, [this, qw] { m_frames.remove(qw); });
        }
    }

    void flush()
    {
        const qint64 now = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
        for (auto it = m_frames.begin(); it != m_frames.end(); ++it) {
            std::vector<qint64> burst;
            {
                QMutexLocker l(&it.value()->lock);
                auto &ns = it.value()->ns;
                if (ns.empty() || now - ns.back() < 150'000'000)
                    continue;
                burst.swap(ns);
            }
            report(it.key(), burst);
        }
    }

    void report(QQuickWindow *w, const std::vector<qint64> &ns)
    {
        // Split at idle gaps (> 100 ms): those are separate updates, not dropped frames.
        std::vector<std::vector<double>> runs(1);
        for (size_t i = 1; i < ns.size(); ++i) {
            const double ms = (ns[i] - ns[i - 1]) / 1e6;
            if (ms > 100.0)
                runs.emplace_back();
            else
                runs.back().push_back(ms);
        }
        QScreen *s = w->screen();
        const double hz = s && s->refreshRate() > 1 ? s->refreshRate() : 60.0;
        const double period = 1000.0 / hz;
        for (auto &iv : runs) {
            if (iv.size() < 5)   // a single update or two, not an animation
                continue;
            double sum = 0;
            int late = 0, missed = 0;
            for (double ms : iv) {
                sum += ms;
                if (ms > 1.5 * period) {
                    ++late;
                    missed += int(std::lround(ms / period)) - 1;
                }
            }
            std::vector<double> sorted = iv;
            std::sort(sorted.begin(), sorted.end());
            auto pct = [&](double p) { return sorted[std::min(sorted.size() - 1, size_t(p * (sorted.size() - 1) + 0.5))]; };
            emitLine(QStringLiteral("frameprobe: %1 on %2@%3Hz frames=%4 dur=%5ms fps=%6 mean=%7 p50=%8 p95=%9 max=%10 late=%11 missed=%12")
                         .arg(w->title().isEmpty() ? QStringLiteral("<untitled>") : w->title(), s ? s->name() : QStringLiteral("?"))
                         .arg(hz, 0, 'f', 0)
                         .arg(iv.size() + 1)
                         .arg(sum, 0, 'f', 0)
                         .arg(iv.size() * 1000.0 / sum, 0, 'f', 1)
                         .arg(sum / iv.size(), 0, 'f', 2)
                         .arg(pct(0.5), 0, 'f', 2)
                         .arg(pct(0.95), 0, 'f', 2)
                         .arg(sorted.back(), 0, 'f', 2)
                         .arg(late)
                         .arg(missed));
        }
    }

    QFile m_file;
    QTimer m_scan, m_flush;
    QHash<QQuickWindow *, std::shared_ptr<WindowFrames>> m_frames;
};

void autoInstallFrameProbe() { installFrameProbe(); }
Q_COREAPP_STARTUP_FUNCTION(autoInstallFrameProbe)

} // namespace

void installFrameProbe()
{
    static bool installed = false;
    if (installed || !qEnvironmentVariableIsSet("SHELF_FRAME_PROBE") || !qobject_cast<QGuiApplication *>(qApp))
        return;
    installed = true;
    // Queued: this also runs from a QCoreApplication pre-routine, before the platform integration exists.
    QMetaObject::invokeMethod(qApp, [] { new FrameProbe(qEnvironmentVariable("SHELF_FRAME_PROBE")); }, Qt::QueuedConnection);
}

} // namespace ShelfKit
