#include "resizekeys.h"

#include "input_event.h"
#include "pointer_input.h"
#include "window.h"
#include "workspace.h"

#include <KDecoration3/Decoration>

#include <QGuiApplication>
#include <QStyleHints>

#include <algorithm>
#include <cmath>

namespace KWin
{

static constexpr Qt::KeyboardModifiers s_keys = Qt::AltModifier | Qt::ShiftModifier;
static constexpr int s_paceMs = 8, s_patienceMs = 100;

static int across(Gravity::Kind g)   // -1: the left edge moves, 1: the right one, 0: neither
{
    switch (g) {
    case Gravity::Left: case Gravity::TopLeft: case Gravity::BottomLeft: return -1;
    case Gravity::Right: case Gravity::TopRight: case Gravity::BottomRight: return 1;
    default: return 0;
    }
}

static int down(Gravity::Kind g)
{
    switch (g) {
    case Gravity::Top: case Gravity::TopLeft: case Gravity::TopRight: return -1;
    case Gravity::Bottom: case Gravity::BottomLeft: case Gravity::BottomRight: return 1;
    default: return 0;
    }
}

static Gravity::Kind edgeOf(Qt::WindowFrameSection s)
{
    switch (s) {
    case Qt::LeftSection: return Gravity::Left;
    case Qt::RightSection: return Gravity::Right;
    case Qt::TopSection: return Gravity::Top;
    case Qt::BottomSection: return Gravity::Bottom;
    case Qt::TopLeftSection: return Gravity::TopLeft;
    case Qt::TopRightSection: return Gravity::TopRight;
    case Qt::BottomLeftSection: return Gravity::BottomLeft;
    case Qt::BottomRightSection: return Gravity::BottomRight;
    default: return Gravity::Center;
    }
}

static bool isPlain(const Window *w)
{
    return w->requestedMaximizeMode() == MaximizeRestore && w->requestedQuickTileMode() == QuickTileMode(QuickTileFlag::None) && !w->tile()
        && !w->isRequestedFullScreen();
}

ResizeKeys::ResizeKeys(QObject *parent)
    : QObject(parent)
    , InputEventFilter(InputFilterOrder::Effects)   // just before KWin's own MoveResizeFilter
{
    connect(workspace(), &Workspace::windowAdded, this, &ResizeKeys::track);
    for (Window *w : workspace()->windows())
        track(w);
    m_pace.setInterval(s_paceMs);
    connect(&m_pace, &QTimer::timeout, this, [this] {
        if (!m_window || !m_dirty)
            return m_pace.stop();
        const QSizeF off = m_window->frameGeometry().size() - m_asked.size();
        if ((std::abs(off.width()) < 1 && std::abs(off.height()) < 1) || m_sent.elapsed() >= s_patienceMs)
            apply();
    });
    input()->installInputEventFilter(this);
}

void ResizeKeys::track(Window *w)
{
    connect(w, &Window::interactiveMoveResizeStarted, this, [this, w] { started(w); });
    connect(w, &Window::interactiveMoveResizeFinished, this, [this, w] {
        if (w == m_window) {
            m_window = nullptr;
            m_pace.stop();
        }
    });
    // KWin takes a step of its own at the start of a drag and when a key goes down
    connect(w, &Window::interactiveMoveResizeStepped, this, [this, w] {
        if (w == m_window && (m_keys & s_keys))
            QMetaObject::invokeMethod(this, [this] { request(); }, Qt::QueuedConnection);
    });
}

void ResizeKeys::started(Window *w)
{
    m_window = nullptr;
    if (!m_down || !w->isInteractiveResize() || !isPlain(w))
        return;
    const Gravity::Kind edge = w->interactiveMoveResizeGravity();
    // Apps that draw their own frame start a resize with the press itself, so for them two starts are the double-click
    if (!w->decoration() && secondClick(w, edge)) {
        QMetaObject::invokeMethod(w, [w, edge, both = bool(input()->keyboardModifiers() & Qt::AltModifier)] {
            if (w->isInteractiveResize())
                w->endInteractiveMoveResize();
            extend(w, edge, both);
        }, Qt::QueuedConnection);
        return;
    }
    m_window = w;
    m_initial = m_asked = w->moveResizeGeometry();
    m_edge = edge;
    m_at = input()->globalPointer();
    m_keys = input()->keyboardModifiers();
    m_engaged = m_dirty = false;
}

bool ResizeKeys::ours() const { return m_window && m_down && m_window->isInteractiveResize() && !m_initial.isEmpty(); }

bool ResizeKeys::pointerMotion(PointerMotionEvent *event)
{
    if (!m_window)
        return false;
    m_at = event->position;
    m_keys = event->modifiers;
    if (!(m_keys & s_keys) || !ours())
        return false;
    request();
    return true;
}

bool ResizeKeys::keyboardKey(KeyboardKeyEvent *event)
{
    if (!m_window || !ours() || (event->key != Qt::Key_Alt && event->key != Qt::Key_Shift))
        return false;
    m_keys = event->modifiers;
    if (m_keys & s_keys) {
        request();
    } else if (std::exchange(m_engaged, false)) {
        m_pace.stop();
        m_dirty = false;
        m_window->updateInteractiveMoveResize(m_at, m_keys);   // KWin goes on from the window's first geometry
    }
    return true;
}

bool ResizeKeys::pointerButton(PointerButtonEvent *event)
{
    if (event->button != Qt::LeftButton)
        return false;
    m_down = event->state == PointerButtonState::Pressed;
    if (!m_down) {
        if (m_dirty && ours())
            apply();
        return false;
    }
    m_pressed = event->position;
    Window *w = input()->pointer()->decoration() ? input()->pointer()->hover() : nullptr;
    if (!w || !w->decoration())
        return false;
    const Gravity::Kind edge = edgeOf(w->decoration()->sectionUnderMouse());
    if (edge != Gravity::Center && w->isResizable() && isPlain(w) && secondClick(w, edge))
        QMetaObject::invokeMethod(w, [w, edge, both = bool(event->modifiers & Qt::AltModifier)] { extend(w, edge, both); }, Qt::QueuedConnection);
    return false;
}

bool ResizeKeys::secondClick(Window *w, Gravity::Kind edge)
{
    const bool second = m_clicked == w && m_clickedEdge == edge && m_click.isValid()
        && m_click.elapsed() <= QGuiApplication::styleHints()->mouseDoubleClickInterval();
    m_clicked = second ? nullptr : w;
    m_clickedEdge = edge;
    m_click.start();
    return second;
}

void ResizeKeys::request()
{
    if (!ours())
        return;
    m_engaged = m_dirty = true;
    if (!m_pace.isActive()) {
        apply();
        m_pace.start();
    }
}

void ResizeKeys::apply()
{
    m_dirty = false;
    m_asked = wanted();
    m_sent.start();
    if (m_asked != m_window->moveResizeGeometry())
        m_window->moveResize(m_asked);
}

RectF ResizeKeys::wanted() const
{
    const bool centre = m_keys & Qt::AltModifier, shape = m_keys & Qt::ShiftModifier;
    const int x = across(m_edge), y = down(m_edge);
    const QPointF d = m_at - m_pressed;
    const qreal both = centre ? 2 : 1;
    const QSizeF from = m_initial.size();
    // How far it may grow: the title bar stays below the menu bar, as in KWin's own resize
    const RectF area = workspace()->clientArea(MaximizeArea, m_window.data(), m_window->output());
    const qreal above = m_initial.top() - area.top();
    const auto tallest = [&](qreal height) {
        if (above < 0)
            return height;
        if (centre && (y || shape))
            return std::min(height, from.height() + 2 * above);
        return y < 0 ? std::min(height, from.height() + above) : height;
    };
    QSizeF size(std::max(1.0, from.width() + both * x * d.x()), std::max(1.0, from.height() + both * y * d.y()));
    if (shape) {
        const qreal sx = size.width() / from.width(), sy = size.height() / from.height();
        qreal s = !x ? sy : !y ? sx : std::abs(sx - 1) > std::abs(sy - 1) ? sx : sy;
        s = std::min(s, tallest(from.height() * s) / from.height());
        // a limit on one side holds the other back too
        const QSizeF may = m_window->constrainFrameSize(from * s);
        if (may.width() > from.width() * s + 1 || may.height() > from.height() * s + 1)
            s = std::max(may.width() / from.width(), may.height() / from.height());
        else
            s = std::min(may.width() / from.width(), may.height() / from.height());
        size = from * s;
    } else {
        size.setHeight(tallest(size.height()));
    }
    size = m_window->constrainFrameSize(QSizeF(std::round(size.width()), std::round(size.height())));
    if (centre)
        return RectF(QPointF(std::round(m_initial.center().x() - size.width() / 2), std::round(m_initial.center().y() - size.height() / 2)), size);
    return RectF(QPointF(x < 0 ? m_initial.right() - size.width() : m_initial.left(), y < 0 ? m_initial.bottom() - size.height() : m_initial.top()), size);
}

void ResizeKeys::extend(Window *w, Gravity::Kind edge, bool both)
{
    if (w->isDeleted() || !w->isResizable() || !isPlain(w))
        return;
    const RectF area = workspace()->clientArea(MaximizeArea, w, w->output()), now = w->moveResizeGeometry();
    const int x = across(edge), y = down(edge);
    RectF to = now;
    if (x < 0 || (x && both)) to.setLeft(std::min(now.left(), area.left()));
    if (x > 0 || (x && both)) to.setRight(std::max(now.right(), area.right()));
    if (y < 0 || (y && both)) to.setTop(std::min(now.top(), area.top()));
    if (y > 0 || (y && both)) to.setBottom(std::max(now.bottom(), area.bottom()));
    const QSizeF size = w->constrainFrameSize(to.size());
    w->moveResize(RectF(QPointF(x < 0 ? to.right() - size.width() : to.left(), y < 0 ? to.bottom() - size.height() : to.top()), size));
}
}
