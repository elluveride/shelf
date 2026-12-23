#pragma once
#include "shelfkit_export.h"

namespace ShelfKit
{

// Frame pacing for every Shelf process (shell + apps), applied automatically when libshelfkit loads (no call needed).
//
// Root cause it fixes: Qt Quick's default GUI animation driver steps animations by the PRIMARY screen's vsync
// interval. As soon as more than one window is exposed (always true for shelf-shell: desktop, menu bar, Dock per
// screen) or vsync looks "broken" (a 200 Hz screen when the primary one is 60 Hz), it falls back to a QTimer of
// int(1000/primaryHz) ms. On the owner's box (primary = HDMI-A-1 @ 60 Hz, main = DP-1 @ 200 Hz) every shell
// animation therefore stepped at ~60 Hz on the 200 Hz screen, and single-window apps ran their first frames 3.3x
// too fast (a 1000 ms animation finished in ~570 ms). Qt's elapsed-timer driver fixes the rate but makes every
// exposed window render continuously while any animation runs.
//
// What happens instead:
//  - at QCoreApplication start-up a frame-synchronous wall-clock driver (motion.cpp, FrameAnimationDriver) is
//    installed before Qt's render loop exists: animations advance once per frame a Qt Quick window renders (driven
//    by the compositor's frame callbacks, so at each screen's own refresh rate) and only dirtied windows render;
//  - QSG_USE_SIMPLE_ANIMATION_DRIVER=1 is set (unless already set) so render-thread Animators use wall-clock time
//    as well instead of the primary screen's vsync.
// SHELF_MOTION_SLOW=<n> (tools/dev/center-motion.py) runs every animation n times slower, to capture single frames.
// A/B switches: SHELF_ANIMATION_DRIVER=qt keeps Qt's GUI driver; QSG_USE_SIMPLE_ANIMATION_DRIVER=0 Qt's vsync one.
SHELFKIT_EXPORT void configureAnimationDriver();

// SHELF_FRAME_PROBE=1 (or =<file>): logs frame-interval statistics per Qt Quick window and animation burst
// ("frameprobe: <title> on DP-1@200Hz frames=.. fps=.. p50=.. p95=.. max=.. late=.."), measured from
// QQuickWindow::frameSwapped on the render thread. A burst ends after 150 ms without a frame. Installed
// automatically at QCoreApplication start-up; a no-op when the variable is unset.
SHELFKIT_EXPORT void installFrameProbe();

} // namespace ShelfKit
