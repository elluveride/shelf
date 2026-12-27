#pragma once
// Apps that stopped answering: the spinning wait cursor over their windows, and "(Not Responding)" in Force Quit. KWin
// pings a window only when it is focused or closed, so one that hangs in use goes unnoticed. This pings the app under
// the pointer and the one that gets the keys while the user does something (at most once a second), and every app while
// somebody asks for all of them (WatchHung, the Force Quit window). Nothing runs while the desk is idle. Our own pings
// never lead to KWin's "not responding" question, which belongs to closing a window.
#include "input_event_spy.h"
#include "x11eventfilter.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <chrono>
#include <memory>

namespace KWin
{
class ClientConnection;
class CursorSource;
class ShapeCursorSource;
class Window;
class X11Window;
class XdgShellInterface;
class XdgToplevelInterface;

class HungWatch : public QObject, public InputEventSpy
{
    Q_OBJECT
public:
    explicit HungWatch(QObject *parent);
    ~HungWatch() override;
    QStringList windows() const { return m_reported; }   // internal ids of the windows whose app doesn't answer
    void watchAll(bool on);

    void pointerMotion(PointerMotionEvent *event) override;
    void pointerButton(PointerButtonEvent *event) override;
    void keyboardKey(KeyboardKeyEvent *event) override;

Q_SIGNALS:
    void windowsChanged(const QStringList &windows);

private:
    using Clock = std::chrono::steady_clock;
    struct Ping {
        quint32 serial = 0;   // 0 = answered
        bool hung = false;
        Clock::time_point sent{};
    };
    struct X11Pongs : X11EventFilter {
        explicit X11Pongs(HungWatch *w);
        bool event(xcb_generic_event_t *event) override;
        HungWatch *watch;
    };
    bool isHung(const Window *w) const;
    static bool due(const Ping &p);
    void add(XdgToplevelInterface *toplevel);
    void track(Window *w);
    void ping(Window *w);
    void pingX11(X11Window *w);
    void checkX11(quint32 window, quint32 serial, unsigned int request, int connection);
    void report();
    void updateCursor();
    void removeCursor();

    QHash<ClientConnection *, Ping> m_clients;   // one per app: a second window of it is as stuck as the first
    QList<XdgToplevelInterface *> m_toplevels;
    QHash<quint32, Ping> m_x11;                  // by X11 window
    quint32 m_x11Serial = 0;
    int m_x11Connection = 0;                     // counts them: a new Xwayland knows nothing of old requests
    std::unique_ptr<X11Pongs> m_x11Pongs;
    QStringList m_reported;
    QTimer m_all;
    std::unique_ptr<ShapeCursorSource> m_wait;   // only while it shows: it is animated
    CursorSource *m_under = nullptr;             // what KWin would show
    bool m_cursorLater = false;
};
}
