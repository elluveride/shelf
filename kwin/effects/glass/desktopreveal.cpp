/*
    shelf-glass: Shelf's "reveal desktop", see desktopreveal.h.
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "desktopreveal.h"

#include "window.h"
#include "workspace.h"

namespace KWin
{

DesktopReveal::DesktopReveal(QObject *parent)
    : QObject(parent)
{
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
        for (Window *w : ws->stackingOrder())
            if (hides(w))
                hide(w);
        if (m_hidden.isEmpty()) {   // nothing to move out of the way (macOS: the click does nothing)
            m_revealed = false;
            m_changing = false;
            return;
        }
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
