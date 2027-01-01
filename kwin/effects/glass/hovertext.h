#pragma once
// Settings > Accessibility > Zoom > Hover Text: only the compositor sees the pointer and the keys everywhere. While Command is
// held by itself this tells shelf-shell which window the pointer is over and where in it (org.shelf.Glass.HoverTextAt); the
// shell asks that app what stands there and shows it large. Another key or a button while it is held makes it a shortcut, and it
// says nothing more until the next time. Off (the default) nothing is watched.
#include "input_event_spy.h"

#include <QObject>
#include <QPointF>
#include <QTimer>

namespace KWin
{
class GlassDBus;

class HoverText : public QObject, public InputEventSpy
{
    Q_OBJECT
public:
    HoverText(GlassDBus *dbus, QObject *parent);
    void setOn(bool on);
    void pointerMotion(PointerMotionEvent *event) override;
    void pointerButton(PointerButtonEvent *event) override;
    void keyboardKey(KeyboardKeyEvent *event) override;

private:
    void held(Qt::KeyboardModifiers now);
    void end();
    void tell();
    GlassDBus *m_dbus;
    QTimer m_hold, m_follow;
    QPointF m_told;
    bool m_on = false, m_showing = false, m_other = false;
};
}
