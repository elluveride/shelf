/*
    shelf-glass: Shelf's "reveal desktop" (Edit Widgets, Click wallpaper to reveal desktop).
    SPDX-License-Identifier: GPL-2.0-or-later

    Why not KWin's own Show Desktop (org.kde.KWin.showDesktop / Workspace::setShowingDesktop):
    KWin types a layer surface by its namespace and only knows plain names ("desktop", "dock", ...). Shelf's surfaces
    are named shelf-* (the glass radii hang off those names), so KWin sees every one of them as a NORMAL window:
      * Show Desktop hides them too (wallpaper, widgets, menu bar, Dock: a black screen), and
      * any Shelf surface that maps or takes focus afterwards (the widget gallery, a menu, Spotlight) "breaks" the
        mode (Workspace::addWaylandWindow / activateWindow call setShowingDesktop(false)), which is why Edit Widgets
        saw showingDesktop flip true -> false within ~20 ms.
    So Shelf hides the app windows itself with the same per-window flag KWin uses (Window::setHiddenByShowDesktop)
    and never touches Shelf's own surfaces. KWin's own paths still bring them back: activating a hidden window
    (Dock click, Cmd+Tab, xdg-activation) calls setShowingDesktop(false), which clears the flag on every window.
*/
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

#include <functional>

namespace KWin
{
class Window;

class DesktopReveal : public QObject
{
    Q_OBJECT

public:
    // isShell(window): true for Shelf's own layer surfaces, which always stay on screen
    explicit DesktopReveal(std::function<bool(Window *)> isShell, QObject *parent = nullptr);

    bool revealed() const { return m_revealed; }
    void setRevealed(bool on);

    // windows the reveal hides: app toplevels and their dialogs; never layer surfaces, docks, desktops, input methods
    static bool hides(Window *w, const std::function<bool(Window *)> &isShell);

Q_SIGNALS:
    void revealedChanged(bool revealed);

private:
    void end();   // the windows came back (here or through KWin): forget them and tell the shell
    void onWindowActivated(Window *w);
    void onNativeShowingDesktop(bool showing);

    std::function<bool(Window *)> m_isShell;
    QList<QPointer<Window>> m_hidden;
    bool m_revealed = false;
    bool m_changing = false;
};

} // namespace KWin
