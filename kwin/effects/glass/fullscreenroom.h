#pragma once
// "Automatically hide and show the menu bar: On Desktop Only / Never": full-screen windows get the display minus the bar.
// KWin has one size for full screen, the whole display, and asks the window for it in Window::moveResize. This changes the
// size before the request goes out (Wayland), so the app hears of one size only, or right after it (X11). The window is still
// a full-screen one for KWin and for itself, and the size it had before is untouched.
// The whole display goes to games (they say so, their desktop entry does, or they hold the pointer) and to windows that
// answer with more than the room or can't be as small: neither may be cut off or scaled (fullscreenrule.h).
#include "fullscreenrule.h"

#include "x11eventfilter.h"

#include <QHash>
#include <QObject>
#include <QTimer>

namespace KWin
{
class LogicalOutput;
class Window;

class FullScreenRoom : public QObject, public X11EventFilter
{
    Q_OBJECT
public:
    explicit FullScreenRoom(QObject *parent);
    void setOn(bool on);
    void shellGone();                       // it may come back in a moment: no resizing to and fro
    bool stays(const LogicalOutput *o) const;   // a full-screen window here leaves the bar its place
    bool event(xcb_generic_event_t *e) override;   // an X11 window asks for a size: KWin refuses that in full screen
    void pointerHeld() { if (m_on && !m_held.isActive()) m_held.start(); }

Q_SIGNALS:
    void changed();

private:
    void adopt(Window *w);
    bool takes(const Window *w) const;      // one of those this is about
    static bool isGame(const Window *w);
    static QRectF outputOf(const Window *w);
    static QRectF roomOn(const LogicalOutput *o);
    void filled(Window *w);
    void settle();
    void giveWhole(Window *w);

    bool m_on = false;
    QHash<const Window *, FullScreenRule::Stay> m_stays;
    QTimer m_settle, m_held, m_gone;
};
}
