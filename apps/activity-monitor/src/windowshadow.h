// Drop shadow for frameless windows (Activity Monitor's unified-toolbar window and its alert): KWin draws it from
// tiles we hand over, matching shelf-decoration's shadow tokens. Same technique as apps/settings/src/main.cpp.
#pragma once

#include <QObject>

class QWindow;

namespace am {

// Attaches to the window for its lifetime; a no-op when built without KF6WindowSystem or off Wayland/X11.
void installWindowShadow(QWindow *window, qreal radius);

} // namespace am
