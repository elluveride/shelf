#pragma once
// Resizing as on the Mac (IDEA2.0 12.3 "Windows"), for every window, Wayland and X11, with KWin's or its own frame:
//  - Option resizes from the centre, Shift keeps the proportions, both together do both; pressed or let go during the drag too;
//  - a double-click on an edge takes that edge (on a corner: those two) to the edge of the screen's free area, with Option also
//    the opposite one. KWin's own double-click maximizes in that direction, so session/xdg/kwinrc turns it off.
// A resize without these keys stays KWin's: the filter looks at the modifiers and lets the event through.
#include "effect/globals.h"
#include "input.h"
#include "utils/gravity.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>

namespace KWin
{
class Window;

class ResizeKeys : public QObject, public InputEventFilter
{
    Q_OBJECT
public:
    explicit ResizeKeys(QObject *parent);

    bool pointerMotion(PointerMotionEvent *event) override;
    bool pointerButton(PointerButtonEvent *event) override;
    bool keyboardKey(KeyboardKeyEvent *event) override;

private:
    void track(Window *w);
    void started(Window *w);
    bool ours() const;           // is this drag to be done here now?
    void request();
    void apply();
    RectF wanted() const;
    bool secondClick(Window *w, Gravity::Kind edge);
    static void extend(Window *w, Gravity::Kind edge, bool both);

    // the drag
    QPointer<Window> m_window;
    RectF m_initial, m_asked;
    Gravity::Kind m_edge = Gravity::Center;
    QPointF m_pressed, m_at;
    bool m_down = false, m_engaged = false, m_dirty = false;
    Qt::KeyboardModifiers m_keys;
    // One step at a time: the next one goes out when the app has drawn the last (or has had its time)
    QTimer m_pace;
    QElapsedTimer m_sent;
    // the last click on an edge
    QPointer<Window> m_clicked;
    Gravity::Kind m_clickedEdge = Gravity::Center;
    QElapsedTimer m_click;
};
}
