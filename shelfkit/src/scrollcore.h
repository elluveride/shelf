// Scrolling as macOS does it, for every Shelf app: what the bar shows, what a click in it does, and how the content moves.
// QML (scrollengine.h, Scroller.qml) and Qt Widgets (apps/common/widgets/overlayscroll.h) only draw it and pass events on;
// this file knows neither Quick nor Widgets, because the widget apps don't link Quick.
//
// - The bar appears when the content moves, goes when it rests, grows under the pointer. Settings > Appearance > Show scroll
//   bars: "auto" (always there with a mouse, as on a Mac; only while scrolling with nothing but a touchpad), "scrolling",
//   "always". Click in the scroll bar to: "page" or "spot", Option does the other. In shell.conf, followed live.
// - A mouse wheel glides from notch to notch and stops dead at the ends. Two fingers on a touchpad move the content 1:1, it
//   coasts when they let go (Wayland sends no momentum), and past an end it stretches and springs back.
#pragma once

#include "shelfkit_export.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <functional>

class QWheelEvent;
class QFileSystemWatcher;

namespace ShelfScroll
{

class SHELFKIT_EXPORT Prefs : public QObject
{
    Q_OBJECT
public:
    static Prefs *instance();
    bool always() const { return m_always; }
    bool jumpsToSpot(bool option) const { return m_spot != option; }
    void reload();
    // is a mouse plugged in? /sys/class/input and udev's notes about it; SHELF_POINTING=mouse|touchpad in tests
    static bool hasMouse();

Q_SIGNALS:
    void changed();

private:
    Prefs();
    void watch();
    QFileSystemWatcher *m_watch;
    QTimer m_soon;
    bool m_always = false, m_spot = false;
};

struct Bounds {
    double min = 0, max = 0, view = 0;   // first and last position, and how much is seen at once
};
struct Knob {
    double start = 0, length = 0;
};
SHELFKIT_EXPORT Knob knob(double track, const Bounds &b, double position);        // shorter while the content is stretched past an end
SHELFKIT_EXPORT double positionAt(double knobStart, double track, const Bounds &b);

// One direction of one scrolling view
class SHELFKIT_EXPORT Axis : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool scrollable READ scrollable NOTIFY changed)
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(bool wide READ wide NOTIFY changed)
    Q_PROPERTY(double track READ track WRITE setTrack NOTIFY changed)
    Q_PROPERTY(double start READ start NOTIFY moved)
    Q_PROPERTY(double length READ length NOTIFY moved)

public:
    explicit Axis(QObject *parent = nullptr);
    std::function<Bounds()> bounds;
    std::function<double()> position;
    std::function<void(double)> apply;      // may be past an end
    std::function<void()> wake;             // call step() every frame until it says false

    bool scrollable() const { return m_scrollable; }
    bool shown() const;
    bool wide() const { return m_scrollable && (m_hovered || m_pressed); }
    double track() const { return m_track; }
    void setTrack(double length);
    double start() const { return m_knob.start; }
    double length() const { return m_knob.length; }

    void sync();                            // the content moved or changed its size
    bool step();                            // the next frame; false: it rests
    bool moving() const { return m_kind != Kind::Rest; }
    void stop();

    void notch(double px);                  // a mouse wheel: glides, stops at the ends
    void fingersDown();
    void fingersMove(double px, double ms); // ms: the event's own clock
    void fingersUp(double ms);

    Q_INVOKABLE void hover(bool in);
    Q_INVOKABLE void press(double at, bool option);   // along the track
    Q_INVOKABLE void drag(double at);
    Q_INVOKABLE void release();

Q_SIGNALS:
    void changed();
    void moved();

private:
    enum class Kind { Rest, Fingers, Glide, Coast, Bounce };
    void start(Kind k);
    void put(double pos);
    void glideTo(double pos);
    void bounce(double edge, double off, double velocity);
    void page();
    double now() const { return double(m_clock.nsecsElapsed()) / 1e6; }

    Kind m_kind = Kind::Rest;
    QElapsedTimer m_clock;
    double m_track = 0, m_put = 0, m_seen = 0;
    double m_t0 = 0, m_from = 0, m_to = 0, m_v = 0, m_raw = 0, m_lastMs = 0;
    Knob m_knob;
    bool m_scrollable = false, m_active = false, m_hovered = false, m_pressed = false, m_first = true;
    double m_grab = -1, m_at = 0;
    int m_pageBy = 0;
    QTimer m_idle, m_repeat;
};

// Which of a view's two directions a wheel event is for; false: neither, let the view around it have it.
class Wheel
{
public:
    bool handle(QWheelEvent *e, Axis *horizontal, Axis *vertical);

private:
    enum class Lock { Open, Horizontal, Vertical, Both, Not };
    Lock m_lock = Lock::Open;
    bool m_down = false;
};

} // namespace ShelfScroll
