/*
    shelf-glass: Shelf's "reveal desktop", see desktopreveal.h.
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "desktopreveal.h"

#include "shelf_tokens.h"

#include "core/output.h"
#include "effect/effecthandler.h"
#include "effect/effectwindow.h"
#include "window.h"
#include "workspace.h"

#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace KWin
{

// Reduce motion lives in the shell's settings (Settings > Accessibility > Display); read it per reveal.
bool DesktopReveal::reduceMotion()
{
    const QSettings s(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf"),
                      QSettings::IniFormat);
    const QString v = s.value(QStringLiteral("Accessibility/reduceMotion"), false).toString().toLower();
    return v == u"true" || v == u"1";
}

DesktopReveal::DesktopReveal(QObject *parent)
    : QObject(parent)
{
    m_curve = QEasingCurve(QEasingCurve::BezierSpline);
    m_curve.addCubicBezierSegment(QPointF(shelf::tokens::motionCurveSpring[0], shelf::tokens::motionCurveSpring[1]),
                                  QPointF(shelf::tokens::motionCurveSpring[2], shelf::tokens::motionCurveSpring[3]),
                                  QPointF(1, 1));
    connect(effects, &EffectsHandler::windowDeleted, this, &DesktopReveal::forget);
    Workspace *ws = Workspace::self();
    // Any app window coming forward ends the reveal (macOS: click a Dock app, Cmd+Tab, open a new window).
    // Activating a HIDDEN window already makes KWin clear every flag (Workspace::activateWindow ->
    // setShowingDesktop(false)); the hiddenByShowDesktopChanged hook in hide() notices that.
    connect(ws, &Workspace::windowActivated, this, [this](Window *w) {
        if (m_revealed && !m_changing && w && hides(w))
            setRevealed(false);
    });
    connect(ws, &Workspace::windowAdded, this, [this](Window *w) {
        if (m_revealed && !m_changing && hides(w))
            setRevealed(false);
    });
}

DesktopReveal::~DesktopReveal()
{
    // the effect is unloaded (reconfigure, KWin quitting): never leave windows hidden behind
    if (Workspace::self())
        setRevealed(false);
    m_moving.clear();
}

void DesktopReveal::forget(EffectWindow *w)
{
    m_moving.remove(w);
}

bool DesktopReveal::transform(const EffectWindow *w, QPointF *offset, qreal *opacity) const
{
    const auto it = m_moving.constFind(w);
    if (it == m_moving.cend() || m_progress <= 0)
        return false;
    if (m_crossfade) {
        *offset = QPointF();
        *opacity = 1 - m_progress;
    } else {
        *offset = (*it)->offset * m_progress;
        *opacity = 1;
    }
    return true;
}

void DesktopReveal::animateTo(qreal target)
{
    m_from = m_progress;
    m_to = target;
    m_start = std::chrono::steady_clock::now();
    m_durationMs = m_crossfade ? shelf::tokens::motionReduceMotionCrossfadeMs : shelf::tokens::motionDesktopRevealMs;
    m_animating = true;
    effects->addRepaintFull();
}

void DesktopReveal::advance()
{
    if (!m_animating)
        return;
    using namespace std::chrono;
    const qreal t = m_durationMs <= 0 ? 1.0
        : std::clamp(duration<qreal, std::milli>(steady_clock::now() - m_start).count() / m_durationMs, 0.0, 1.0);
    // the crossfade is linear opacity; the slide follows the panel spring
    m_progress = m_from + (m_to - m_from) * (m_crossfade ? t : m_curve.valueForProgress(t));
    effects->addRepaintFull();
    if (t < 1)
        return;
    m_animating = false;
    m_progress = m_to;
    if (m_to <= 0) {   // back in place: windows paint normally again
        m_moving.clear();
        return;
    }
    // at the edge: keep them painted (peeking) unless nothing would show
    if (m_crossfade || shelf::tokens::motionDesktopRevealPeek <= 0)
        for (auto &m : m_moving)
            m->keep.reset();
}

bool DesktopReveal::hides(const Window *w)
{
    if (!w || w->isDeleted() || !w->isClient())
        return false;
    // KWin doesn't export LayerShellV1Window (no qobject_cast); the class name is enough to leave every layer
    // surface alone (Shelf's are typed Normal, see the header)
    if (w->inherits("KWin::LayerShellV1Window"))
        return false;
    return !(w->isDock() || w->isDesktop() || w->isNotification() || w->isCriticalNotification()
             || w->isOnScreenDisplay() || w->isAppletPopup() || w->isPopupWindow() || w->isInputMethod()
             || w->isLockScreen() || w->isLockScreenOverlay() || w->isInternal());
}

void DesktopReveal::hide(Window *w)
{
    if (w->isHiddenByShowDesktop())
        return;
    // slide to the nearer side edge, leaving `peek` px on screen
    if (EffectWindow *ew = w->effectWindow(); ew && w->isShown()) {   // minimized ones just get the flag
        auto m = std::make_shared<Moving>();
        m->window = w;
        const RectF g = w->frameGeometry();
        const Rect screen = w->output() ? w->output()->geometry() : Rect(g.toAlignedRect());
        const qreal peek = shelf::tokens::motionDesktopRevealPeek;
        const qreal dx = g.center().x() < screen.center().x() ? screen.left() + peek - g.right()
                                                               : screen.right() - peek - g.left();
        m->offset = QPointF(dx, 0);
        m->keep = std::make_unique<EffectWindowVisibleRef>(ew, EffectWindow::PAINT_DISABLED);
        m_moving.insert(ew, m);
    }
    w->setHiddenByShowDesktop(true);
    m_hidden.append(w);
    connect(w, &Window::hiddenByShowDesktopChanged, this, [this, w] {
        // KWin brought it back (activation of a hidden window clears the flag on every window)
        if (m_revealed && !m_changing && !w->isHiddenByShowDesktop())
            end();
    });
}

void DesktopReveal::setRevealed(bool on)
{
    if (on == m_revealed)
        return;
    Workspace *ws = Workspace::self();
    m_changing = true;
    if (on) {
        m_revealed = true;
        m_crossfade = reduceMotion();
        m_moving.clear();   // a slide back still running: start over from where the windows are now
        const qreal from = m_progress;
        for (Window *w : ws->stackingOrder())
            if (hides(w))
                hide(w);
        if (m_hidden.isEmpty()) {   // nothing to move out of the way (macOS: the click does nothing)
            m_revealed = false;
            m_changing = false;
            m_progress = 0;
            return;
        }
        m_progress = from;
        animateTo(1);
        // a hidden window must not keep the keyboard: nothing is active until the user picks something (the
        // shell's desktop surface takes focus on click, the menu bar shows Finder)
        if (Window *a = ws->activeWindow(); a && a->isHiddenByShowDesktop())
            ws->activateWindow(nullptr);
        m_changing = false;
        Q_EMIT revealedChanged(true);
        return;
    }
    for (const QPointer<Window> &w : std::as_const(m_hidden))
        if (w)
            w->setHiddenByShowDesktop(false);
    m_changing = false;
    end();
}

void DesktopReveal::end()
{
    for (const QPointer<Window> &w : std::as_const(m_hidden))
        if (w)
            disconnect(w, &Window::hiddenByShowDesktopChanged, this, nullptr);
    m_hidden.clear();
    if (!m_revealed)
        return;
    m_revealed = false;
    // slide back from wherever they are (shown again already: no visible refs needed)
    for (auto &m : m_moving)
        m->keep.reset();
    animateTo(0);
    // like KWin leaving Show Desktop: the most recent app window comes back to the front with focus, unless the
    // user is already focusing something else (a shell surface, a window being activated)
    Workspace *ws = Workspace::self();
    if (!ws->activeWindow()) {
        // topmost app window first; activation restacks, so stop right after it
        for (auto it = ws->stackingOrder().crbegin(); it != ws->stackingOrder().crend(); ++it)
            if (hides(*it) && (*it)->isOnCurrentDesktop() && (*it)->isShown() && (*it)->wantsInput()) {
                ws->activateWindow(*it);
                break;
            }
    }
    Q_EMIT revealedChanged(false);
}

} // namespace KWin
