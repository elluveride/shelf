#pragma once
#include "shelfkit_export.h"

#include <QtTypes>

// Xwayland, which draws the windows of X11 apps, can get stuck (a graphics error does it). Then it doesn't notice that an app
// has ended, so the app's window stays, and no force quit gets rid of it. KWin starts a new Xwayland when the old one ends.
namespace ShelfKit::Xwayland
{
enum class State { None, Answers, Stuck };   // None: there isn't one, or it isn't certain which is this session's

SHELFKIT_EXPORT qint64 process();            // this session's Xwayland, 0 = none or not certain
SHELFKIT_EXPORT State state(int msecs);      // waits up to msecs for a sign of life: not for a UI thread
// Ends it when it gives no sign of life twice, 4 s each; its other apps are frozen by then too. Blocks. True: it was ended.
SHELFKIT_EXPORT bool endIfStuck();
}
