#pragma once
// Menu bar over full-screen apps (IDEA.md 5.1): the shell's bar sits under full-screen windows, and only the
// compositor sees the pointer there. This watches for the pointer resting on the top edge of a screen whose front
// window is full screen and tells shelf-shell (org.shelf.Glass.FullScreenEdge(screen, inside)); the shell slides its
// bar in and decides when it goes (an open menu keeps it).
// With "Automatically hide and show the menu bar: Always" (setAlways) every screen's edge does it, whatever is in front.
// Never while the pointer is locked or confined (games), a button is held (drags), a full-screen effect runs or the
// session is locked.
#include "input_event_spy.h"

#include <QObject>
#include <QPointF>
#include <QString>
#include <QTimer>

namespace KWin
{
class GlassDBus;
class LogicalOutput;

class FullScreenBar : public QObject, public InputEventSpy
{
    Q_OBJECT
public:
    FullScreenBar(GlassDBus *dbus, QObject *parent);
    void pointerMotion(PointerMotionEvent *event) override;
    void pointerButton(PointerButtonEvent *event) override;
    void setAlways(bool on);

private:
    static bool blocked();                         // games, effects, lock screen
    static bool covered(const LogicalOutput *o);   // its front window is full screen
    bool hidden(const LogicalOutput *o) const { return m_always || covered(o); }   // the bar isn't there by itself
    static LogicalOutput *outputNamed(const QString &name);
    static int edgeHeight(const LogicalOutput *o);
    void check(const QPointF &pos, bool buttons);
    void setInside(const QString &screen);         // "" = nowhere
    void recheck();                                // the full-screen window left, closed or lost the screen

    GlassDBus *m_dbus;
    QTimer m_dwell;
    QString m_candidate;   // screen whose edge the pointer rests on
    QString m_inside;      // last reported
    bool m_always = false;
};
}
