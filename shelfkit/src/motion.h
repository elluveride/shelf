#pragma once
#include "shelfkit_export.h"

namespace ShelfKit
{

// Frame pacing for every Shelf process (shell + apps), applied automatically when libshelfkit loads.
//
// Qt Quick's default animation driver steps animations by the PRIMARY screen's vsync interval and, as soon as more
// than one window is exposed (always true for shelf-shell: desktop, menu bar, Dock per screen) or vsync looks
// "broken" (a 200 Hz screen when the primary one is 60 Hz), falls back to a QTimer of int(1000/primaryHz) ms. On the
// owner's box (primary = HDMI-A-1 @ 60 Hz, main = DP-1 @ 200 Hz) every QML animation therefore advanced at ~60 Hz on
// the 200 Hz screen. The elapsed-timer driver (QSG_USE_SIMPLE_ANIMATION_DRIVER) samples wall-clock time in each
// window's polishAndSync, which the threaded render loop runs once per frame callback of the animating window, so
// animations step at the refresh rate of whatever screen the surface is on.
//
// An explicit QSG_USE_SIMPLE_ANIMATION_DRIVER (e.g. =0 for A/B measurements) is left alone.
SHELFKIT_EXPORT void configureAnimationDriver();

// SHELF_FRAME_PROBE=1 (or =<file>): logs frame-interval statistics per Qt Quick window and animation burst
// ("frameprobe: <title> on DP-1@200Hz frames=.. fps=.. p50=.. p95=.. max=.. late=.."), measured from
// QQuickWindow::frameSwapped on the render thread. A burst ends after 150 ms without a frame. Installed
// automatically at QCoreApplication start-up; a no-op when the variable is unset.
SHELFKIT_EXPORT void installFrameProbe();

} // namespace ShelfKit
