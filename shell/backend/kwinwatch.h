#pragma once

// KWin crashed and its wrapper starts it again. Qt then connects anew (QT_WAYLAND_RECONNECT=1 in every Plasma session), which works
// for a shell at rest. But during a start it ended in two of five tries with a shell that hangs for good, without menu bar
// and Dock: Qt and KGuiAddons' clipboard thread wait for each other. systemd doesn't notice, so the shell watches itself:
// - until the desktop has been there for a while, a lost connection ends it; the next start takes a second;
// - later it may connect anew, but has to draw something within BackSecs. A timer signal ends it if not, whatever hangs.
namespace KWinWatch
{
inline constexpr int BackSecs = 20;
void install(void (*leaving)());   // after QGuiApplication; `leaving` runs before it ends itself during a start
void settled();                    // the desktop has been there for a while
void drawn();                      // a surface has drawn a frame (any thread)
}
