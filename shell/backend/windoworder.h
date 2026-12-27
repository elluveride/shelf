#pragma once
#include <QHash>
#include <QRect>
#include <QSet>
#include <QString>
#include <QStringList>

// Pure window-order rules for WindowTracker (IDEA.md 5.3), kept separate so tst_windoworder can check them.
namespace WindowOrder
{
// most recently active first: `uuid` moves to the front
QStringList touch(const QStringList &mru, const QString &uuid);

// Cmd+` (reverse = Cmd+Shift+`) among one app's windows `candidates` (any order). Forward brings the next window
// to the front and sends the front one to the back of the app's cycle, so repeated presses visit every window (macOS),
// instead of toggling between the two most recent. Returns the window to activate ("" = nothing to do) and the new
// MRU list to keep.
struct Cycle {
    QString target;
    QStringList mru;
};
Cycle cycle(const QStringList &mru, const QStringList &candidates, bool reverse);

// The order to bring an app's hidden windows back in: least recent first, so the most recent ends up in front.
QStringList unhideOrder(const QStringList &mru, const QStringList &hidden);

// Activating an app (Cmd+Tab, Dock click): bring its on-screen windows forward least recent first, so they keep
// their stacking and the last used one ends up in front and focused. Minimized windows stay in the Dock unless the
// app has nothing on screen; then only its most recent minimized window comes back.
QStringList raiseOrder(const QStringList &mru, const QStringList &shown, const QStringList &minimized);

// Whether one window that was used later lies over all of `uuid`, on a virtual desktop they share. Several that do so together
// don't count, and a window nobody has used yet is never called covered: a wrong "no" costs a little power, a wrong "yes" would
// freeze something one can see. Minimized windows aren't in `windows`.
struct Place {
    QRect rect;
    QSet<QString> desktops;   // none = all
};
bool covered(const QStringList &mru, const QHash<QString, Place> &windows, const QString &uuid);
}
