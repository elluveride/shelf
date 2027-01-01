#include "fullscreenbar.h"
#include "fullscreenroom.h"
#include "glass.h"

#include "shelf_tokens.h"

#include "core/output.h"
#include "effect/effecthandler.h"
#include "input.h"
#include "input_event.h"
#include "pointer_input.h"
#include "wayland_server.h"
#include "window.h"
#include "workspace.h"

namespace KWin
{

FullScreenBar::FullScreenBar(GlassDBus *dbus, QObject *parent)
    : QObject(parent)
    , m_dbus(dbus)
    , m_room(new FullScreenRoom(this))
{
    connect(m_room, &FullScreenRoom::changed, this, &FullScreenBar::recheck);
    m_dwell.setSingleShot(true);
    m_dwell.setInterval(int(shelf::tokens::fullScreenBar_dwellMs));
    connect(&m_dwell, &QTimer::timeout, this, [this] {
        const LogicalOutput *o = outputNamed(m_candidate);
        const auto *pointer = input()->pointer();
        if (!o || blocked() || pointer->areButtonsPressed() || !hidden(o))
            return;
        const QPointF p = pointer->pos();
        if (o->geometryF().contains(p) && p.y() < o->geometryF().y() + edgeHeight(o))
            setInside(m_candidate);
    });
    connect(workspace(), &Workspace::stackingOrderChanged, this, &FullScreenBar::recheck);
    connect(workspace(), &Workspace::currentDesktopChanged, this, &FullScreenBar::recheck);
    input()->installInputEventSpy(this);
}

LogicalOutput *FullScreenBar::outputNamed(const QString &name)
{
    if (!name.isEmpty())
        for (LogicalOutput *o : workspace()->outputs())
            if (o->name() == name)
                return o;
    return nullptr;
}

bool FullScreenBar::hidden(const LogicalOutput *o) const
{
    return !m_room->stays(o) && (m_always || covered(o));
}

bool FullScreenBar::blocked()
{
    return input()->pointer()->isConstrained() || effects->activeFullScreenEffect() || waylandServer()->isScreenLocked();
}

bool FullScreenBar::covered(const LogicalOutput *o)
{
    const auto &order = workspace()->stackingOrder();
    for (auto it = order.crbegin(); it != order.crend(); ++it) {
        const Window *w = *it;
        // Shelf's own surfaces (and any other panel) lie above or below without changing who has the screen
        if (w->isDeleted() || !w->isClient() || !w->isShown() || !w->isOnCurrentDesktop() || w->output() != o
            || w->isPopupWindow() || w->isSpecialWindow() || w->inherits("KWin::LayerShellV1Window"))
            continue;
        return w->isFullScreen();
    }
    return false;
}

// A display above this one: the pointer passes through the edge instead of stopping there, so a taller strip.
int FullScreenBar::edgeHeight(const LogicalOutput *o)
{
    const auto g = o->geometryF();
    for (const LogicalOutput *other : workspace()->outputs()) {
        const auto h = other->geometryF();
        if (other != o && qAbs(h.bottom() - g.top()) < 1 && h.left() < g.right() && h.right() > g.left())
            return int(shelf::tokens::fullScreenBar_innerEdge);
    }
    return int(shelf::tokens::fullScreenBar_edge);
}

void FullScreenBar::pointerMotion(PointerMotionEvent *event)
{
    check(event->position, event->buttons != Qt::NoButton);
}

void FullScreenBar::pointerButton(PointerButtonEvent *)
{
    m_dwell.stop();   // a click on the edge belongs to the app
}

void FullScreenBar::check(const QPointF &pos, bool buttons)
{
    if (blocked()) {
        if (!buttons && input()->pointer()->isConstrained())
            m_room->pointerHeld();
        m_dwell.stop();
        setInside(QString());
        return;
    }
    if (!m_inside.isEmpty()) {
        const LogicalOutput *o = outputNamed(m_inside);
        if (o && o->geometryF().contains(pos)
            && pos.y() < o->geometryF().y() + shelf::tokens::menuBarHeight + shelf::tokens::fullScreenBar_leaveSlack)
            return;
        setInside(QString());
    }
    const LogicalOutput *o = buttons ? nullptr : workspace()->outputAt(pos);
    // cheapest test first: this runs on every pointer event
    if (!o || pos.y() >= o->geometryF().y() + shelf::tokens::fullScreenBar_innerEdge
        || pos.y() >= o->geometryF().y() + edgeHeight(o) || !hidden(o)) {
        m_dwell.stop();
        return;
    }
    if (m_dwell.isActive() && m_candidate == o->name())
        return;
    m_candidate = o->name();
    m_dwell.start();
}

void FullScreenBar::setAlways(bool on)
{
    m_always = on;
    recheck();
}

void FullScreenBar::setStays(bool on)
{
    m_room->setOn(on);
    recheck();
}

void FullScreenBar::shellGone()
{
    setAlways(false);
    m_room->shellGone();
}

void FullScreenBar::setInside(const QString &screen)
{
    if (screen == m_inside)
        return;
    const QString old = m_inside;
    m_inside = screen;
    if (!old.isEmpty())
        Q_EMIT m_dbus->FullScreenEdge(old, false);
    if (!screen.isEmpty())
        Q_EMIT m_dbus->FullScreenEdge(screen, true);
}

void FullScreenBar::recheck()
{
    QStringList screens, bars;
    for (const LogicalOutput *o : workspace()->outputs())
        if (covered(o))
            screens << o->name();
    for (const LogicalOutput *o : workspace()->outputs())
        if (m_room->stays(o))
            bars << o->name();
    if (bars != m_dbus->m_barStays) {
        m_dbus->m_barStays = bars;
        Q_EMIT m_dbus->BarStaysScreens(bars);
    }
    if (screens != m_dbus->m_fullScreen) {
        m_dbus->m_fullScreen = screens;
        Q_EMIT m_dbus->FullScreenScreens(screens);
    }
    if (m_inside.isEmpty())
        return;
    const LogicalOutput *o = outputNamed(m_inside);
    if (!o || !hidden(o)) {
        const QString screen = m_inside;
        setInside(QString());
        Q_EMIT m_dbus->FullScreenEdgeGone(screen);
    }
}
}
