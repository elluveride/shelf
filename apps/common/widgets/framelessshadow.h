#pragma once
class QWindow;
namespace shelfui {
// KWin drop shadow for the frameless window (tokens shadow.active/inactive), like System Settings'. No-op without
// KF6WindowSystem or off Wayland/X11.
void attachWindowShadow(QWindow *window);
}
