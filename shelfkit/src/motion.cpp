// Frame pacing + frame-interval probe for every Shelf process (see motion.h).

#include "motion.h"

#include <QAnimationDriver>
#include <QCoreApplication>
#include <QElapsedTimer>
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
        const QByteArray loop = qgetenv("QSG_RENDER_LOOP").isEmpty() ? QByteArray("default(threaded)") : qgetenv("QSG_RENDER_LOOP");
        const bool qtDriver = qgetenv("SHELF_ANIMATION_DRIVER") == "qt";
        emitLine(QStringLiteral("frameprobe: pid %1 render loop %2, animation driver %3")
                     .arg(QCoreApplication::applicationPid())
                     .arg(QString::fromLatin1(loop),
                          !qtDriver ? QStringLiteral("shelf frame-synchronous")
                          : qgetenv("QSG_USE_SIMPLE_ANIMATION_DRIVER") == "1" ? QStringLiteral("qt elapsed-timer")
                                                                              : QStringLiteral("qt vsync(primary screen)")));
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

// GUI-thread animation driver, frame-synchronous on every screen without forcing idle windows to render.
//
// Qt's elapsed-timer driver (QSG_USE_SIMPLE_ANIMATION_DRIVER) fixes the stepping rate, but while any animation runs
// the threaded loop posts an update to EVERY exposed window and each one keeps re-requesting frames: opening
// Notification Center re-rendered both desktops, menu bars and Docks at 200/60 Hz (measured). This driver advances
// wall-clock time once per frame a Qt Quick window renders (its UpdateRequest, i.e. the compositor's frame
// callback), so animations step at each surface's own refresh rate; only windows whose items the animation
// actually dirtied render. A coarse timer keeps non-visual animations (and the first tick) going when no
// window is rendering. Installed before the render loop exists, so Qt's own GUI driver never takes over (Qt warns
// "animation driver already installed" once per process); render-thread Animators keep Qt's elapsed-timer driver.
class FrameAnimationDriver : public QAnimationDriver
{
public:
    explicit FrameAnimationDriver(QObject *parent) : QAnimationDriver(parent)
    {
        m_fallback.setInterval(Rest);
        connect(&m_fallback, &QTimer::timeout, this, [this] {
            if (m_early > 0 && --m_early == 0)
                rest();
            if (m_clock.elapsed() - m_lastAdvance >= m_fallback.interval() - 1)
                tick();
        });
    }

    void start() override
    {
        m_clock.start();
        m_lastAdvance = -1000;
        QAnimationDriver::start();
        // The first advance is at 0 ms: nothing has moved yet, so nothing asks for a frame. Left to the 16 ms fallback the
        // first step came late and big (3 of the menu bar's 28 px, a twelfth of a spring). A few quick ones get frames going.
        m_early = 5;
        m_fallback.setTimerType(Qt::PreciseTimer);
        m_fallback.start(Early);
        QTimer::singleShot(0, this, [this] { if (isRunning()) tick(); });   // first values without waiting
    }
    void stop() override
    {
        m_fallback.stop();
        QAnimationDriver::stop();
    }
    qint64 elapsed() const override { return m_clock.isValid() ? qint64(m_clock.elapsed() / m_slow) : 0; }
    void advance() override { advanceAnimation(); }

    bool eventFilter(QObject *o, QEvent *e) override
    {
        // A window is producing a frame. Advance right after it has synced (queued: the threaded loop's
        // polishAndSync runs inside this event), like Qt's own vsync driver: the new values dirty exactly the items
        // they animate, whose windows then request the next frame callback. Advancing before the frame instead
        // merged those requests into the frame in flight and the chain fell back to the timer (~30 fps, measured).
        // Several windows updating on the same vsync share one advance.
        if (e->type() == QEvent::UpdateRequest && isRunning() && !m_tickQueued && qobject_cast<QQuickWindow *>(o)) {
            m_tickQueued = true;
            QMetaObject::invokeMethod(this, [this] {
                m_tickQueued = false;
                if (!isRunning())
                    return;
                if (m_early > 0)
                    rest();
                // The clock has 1 ms resolution: an advance in the same millisecond as the last one changes nothing,
                // dirties nothing and so would end the frame chain (it then limped along on the 16 ms fallback,
                // measured). Advance a millisecond later instead.
                if (m_clock.elapsed() - m_lastAdvance >= 1)
                    tick();
                else
                    QTimer::singleShot(1, Qt::PreciseTimer, this, [this] { if (isRunning()) tick(); });
            }, Qt::QueuedConnection);
        }
        return false;
    }

private:
    static constexpr int Rest = 16, Early = 4;   // ms
    void rest()   // frames come by themselves now, or nothing on screen moves
    {
        m_early = 0;
        m_fallback.setTimerType(Qt::CoarseTimer);
        m_fallback.setInterval(Rest);
    }
    void tick()
    {
        m_lastAdvance = m_clock.elapsed();
        advance();
    }
    QElapsedTimer m_clock;
    const double m_slow = std::max(1.0, qEnvironmentVariable("SHELF_MOTION_SLOW", QStringLiteral("1")).toDouble());
    QTimer m_fallback;
    qint64 m_lastAdvance = -1000;
    bool m_tickQueued = false;
    int m_early = 0;
};

void installShelfAnimationDriver()
{
    if (qgetenv("SHELF_ANIMATION_DRIVER") == "qt" || !qobject_cast<QGuiApplication *>(qApp))
        return;
    auto *driver = new FrameAnimationDriver(qApp);
    driver->install();
    qApp->installEventFilter(driver);
}

void autoInstall()
{
    installShelfAnimationDriver();
    installFrameProbe();
}
Q_COREAPP_STARTUP_FUNCTION(autoInstall)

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
