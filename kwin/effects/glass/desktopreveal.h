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
    Motion (macOS Show Desktop / click wallpaper): the windows don't vanish, they slide aside to the left/right screen
    edge with the panel spring and stay peeking in by motion.desktopRevealPeek; ending the reveal slides them back.
    Hidden windows are kept painted with an EffectWindowVisibleRef while they move or peek; ShelfGlassEffect paints
    the translation (prePaintWindow/paintWindow ask transform()). Reduce motion (shell.conf Accessibility) crossfades
    instead and leaves nothing peeking.

    So Shelf hides the app windows itself with the same per-window flag KWin uses (Window::setHiddenByShowDesktop)
    and never touches layer surfaces. KWin's own paths still bring them back: activating a hidden window (Dock click,
    Cmd+Tab, xdg-activation) calls setShowingDesktop(false), which clears the flag on every window; a new app window
    or the activation of any app window ends the reveal here too.
*/
#pragma once

#include <QEasingCurve>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>

#include <chrono>
#include <memory>

namespace KWin
{
class EffectWindow;
class EffectWindowVisibleRef;
class Window;

class DesktopReveal : public QObject
{
    Q_OBJECT

public:
    explicit DesktopReveal(QObject *parent = nullptr);
    ~DesktopReveal() override;

    bool revealed() const { return m_revealed; }
    void setRevealed(bool on);

    // windows the reveal hides: app toplevels and their dialogs; never layer surfaces (any client's), docks,
    // desktops, notifications, OSDs, popups, input methods or the lock screen
    static bool hides(const Window *w);
    static bool reduceMotion();   // the shell's setting (shell.conf Accessibility), read on every call

    // painting (called by ShelfGlassEffect every frame)
    bool animating() const { return m_animating; }
    // offset and opacity to paint w with; false = paint it normally
    bool transform(const EffectWindow *w, QPointF *offset, qreal *opacity) const;
    void advance();   // prePaintScreen: step the slide to now; finishes it when it arrives

Q_SIGNALS:
    void revealedChanged(bool revealed);

private:
    void hide(Window *w);
    void end();   // the windows came back (here or through KWin): forget them and tell the shell
    void animateTo(qreal target);
    void forget(EffectWindow *w);

    struct Moving {
        QPointer<Window> window;
        QPointF offset;                               // at progress 1 (window pushed to its edge)
        std::unique_ptr<EffectWindowVisibleRef> keep; // painted although hidden (sliding out, peeking)
    };
    QHash<const EffectWindow *, std::shared_ptr<Moving>> m_moving;
    qreal m_progress = 0;      // eased position 0 (in place) .. 1 (at the edge)
    qreal m_from = 0, m_to = 0;
    std::chrono::steady_clock::time_point m_start;
    int m_durationMs = 0;
    bool m_animating = false;
    bool m_crossfade = false;  // Reduce motion
    QEasingCurve m_curve;

    QList<QPointer<Window>> m_hidden;
    bool m_revealed = false;
    bool m_changing = false;
};

} // namespace KWin
