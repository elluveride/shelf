#pragma once
// Two small D-Bus tools that live in the compositor because only it sees them (IDEA.md 4.3, M3 gate "all gestures
// track 1:1 at 200 Hz"):
//  - org.shelf.Frames at /ShelfFrames: KWin's own presentation timestamps per output (RenderLoop::framePresented)
//    between Start() and Stop(), so Mission Control / Space switch pacing can be measured on the real 200 Hz display.
//    Idle cost is zero (nothing is connected until Start).
//  - org.shelf.DevInput at /ShelfDevInput, only when KWin runs with SHELF_DEV_INPUT=1 (the nested harness): injects
//    touchpad swipe/pinch gestures into KWin's input pipeline exactly like libinput would, on a fixed in-process
//    cadence (default 5 ms = 200 Hz), so gesture tracking can be tested on a box without a touchpad.
#include <QDBusContext>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QTimer>

namespace KWin
{
class RenderLoop;

class FramesDBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Frames")

public:
    explicit FramesDBus(QObject *parent);

public Q_SLOTS:
    void Start();
    // JSON {"outputs": [{"name", "refreshHz", "frames", "intervalsMs": [...]}]}; stops recording.
    QString Stop();

private:
    struct Track {
        QString name;
        double refreshHz = 0;
        qint64 last = 0;   // ns
        QList<double> intervals;
    };
    QHash<RenderLoop *, Track> m_tracks;
    QList<QMetaObject::Connection> m_conns;
};

class DevInputDBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.DevInput")

public:
    explicit DevInputDBus(QObject *parent);
    static bool enabled();

public Q_SLOTS:
    // Step-wise control (each call is one libinput event).
    void SwipeBegin(int fingers);
    void SwipeUpdate(double dx, double dy);
    void SwipeEnd();
    void SwipeCancel();
    void PinchBegin(int fingers);
    void PinchUpdate(double scale);
    void PinchEnd();
    // A whole gesture on KWin's clock: `steps` updates of (dx, dy)/steps every intervalMs, then end (end=true) or
    // stay held until SwipeEnd()/SwipeCancel(). Returns at once; the events run inside the compositor.
    void Swipe(int fingers, double dx, double dy, int steps, int intervalMs, bool end);
    // Pinch from scale 1 to `scale` (< 1 = pinch in) in `steps` updates.
    void Pinch(int fingers, double scale, int steps, int intervalMs, bool end);
    // Two-finger scroll: `steps` finger-axis events of (dx, dy)/steps every intervalMs (natural = the touchpad scrolls
    // naturally), then the zero event libinput sends when the fingers lift.
    void Scroll(double dx, double dy, int steps, int intervalMs, bool natural);
    // The desktop's entrance after the lock screen, without locking anything (unlockanimation.h)
    void PlayUnlock();
    // What KWin says after the computer woke (Session::awoke), without sleeping
    void Wake();
    // Log of the events sent so far: "t_ms kind value" lines (cleared by SwipeBegin/PinchBegin).
    QString Log();

private:
    void step();
    QTimer m_timer;
    QElapsedTimer m_clock;
    QStringList m_log;
    enum class Kind { None, Swipe, Pinch, Scroll } m_kind = Kind::None;
    QPointF m_delta;
    double m_scaleFrom = 1, m_scaleTo = 1, m_scale = 1;
    int m_steps = 0, m_done = 0;
    bool m_end = true;
    bool m_natural = true;
    void axis(double dx, double dy);
};
}
