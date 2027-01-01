#include "hovertext.h"
#include "glass.h"

#include "shelf_tokens.h"

#include "core/output.h"
#include "effect/effecthandler.h"
#include "input.h"
#include "input_event.h"
#include "pointer_input.h"
#include "wayland_server.h"
#include "window.h"

namespace KWin
{

HoverText::HoverText(GlassDBus *dbus, QObject *parent)
    : QObject(parent)
    , m_dbus(dbus)
{
    m_hold.setSingleShot(true);
    m_hold.setInterval(int(shelf::tokens::hoverText_holdMs));
    connect(&m_hold, &QTimer::timeout, this, [this] { m_showing = true; tell(); });
    m_follow.setSingleShot(true);
    m_follow.setInterval(int(shelf::tokens::hoverText_followMs));
    connect(&m_follow, &QTimer::timeout, this, &HoverText::tell);
}

void HoverText::setOn(bool on)
{
    if (on == m_on)
        return;
    m_on = on;
    if (on) {
        input()->installInputEventSpy(this);
        connect(input(), &InputRedirection::keyboardModifiersChanged, this, &HoverText::held);
    } else {
        input()->uninstallInputEventSpy(this);
        disconnect(input(), nullptr, this, nullptr);
        end();
    }
}

void HoverText::held(Qt::KeyboardModifiers now)
{
    const auto keys = now & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (keys == Qt::NoModifier)
        m_other = false;
    if (keys == Qt::MetaModifier && !m_other && !input()->pointer()->areButtonsPressed())
        m_hold.start();
    else
        end();
}

void HoverText::end()
{
    m_hold.stop();
    m_follow.stop();
    if (std::exchange(m_showing, false))
        Q_EMIT m_dbus->HoverTextGone();
}

void HoverText::keyboardKey(KeyboardKeyEvent *event)
{
    switch (event->key) {
    case Qt::Key_Meta: case Qt::Key_Super_L: case Qt::Key_Super_R: case Qt::Key_Shift: case Qt::Key_Control: case Qt::Key_Alt: case Qt::Key_AltGr:
        return;   // held() hears of these
    default:
        if (event->state == KeyboardKeyState::Released)
            return;
        m_other = true;   // Cmd+C
        end();
    }
}

void HoverText::pointerButton(PointerButtonEvent *)
{
    m_other = true;
    end();
}

void HoverText::pointerMotion(PointerMotionEvent *)
{
    if (m_showing && !m_follow.isActive())
        m_follow.start();
}

void HoverText::tell()
{
    const QPointF at = input()->pointer()->pos();
    if (!m_showing || waylandServer()->isScreenLocked() || effects->activeFullScreenEffect() || input()->pointer()->isConstrained())
        return end();
    Window *w = input()->findToplevel(at);
    const LogicalOutput *o = effects->screenAt(at.toPoint()) ? effects->screenAt(at.toPoint()) : nullptr;
    if (!w || w->isDeleted() || !o)
        return;
    const QPointF in = at - QPointF(w->clientGeometry().topLeft()), on = at - QPointF(o->geometryF().topLeft());
    Q_EMIT m_dbus->HoverTextAt(int(w->pid()), w->captionNormal(), in.x(), in.y(), w->clientGeometry().width(), w->clientGeometry().height(), o->name(), on.x(), on.y());
}
}
