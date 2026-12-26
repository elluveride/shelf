#pragma once
#include <functional>

// KWin crashed and its wrapper starts it again. Qt then connects anew (QT_WAYLAND_RECONNECT=1 in every Plasma session), which works
// for a shell at rest. But during a start it ended in two of five tries with a shell that hangs for good, without menu bar
// and Dock: Qt and KGuiAddons' clipboard thread wait for each other. systemd doesn't notice, so the shell watches itself:
// - until the desktop has been there for a while, a lost connection ends it; the next start takes a second;
// - later it may connect anew, but has to draw something within BackSecs. A timer signal ends it if not, whatever hangs.
namespace KWinWatch
{
inline constexpr int BackSecs = 20;
void install(void (*leaving)());   // after QGuiApplication; `leaving` runs before it ends itself during a start
// Once a lost connection is there again: closed panels kept ready still hold graphics contexts of the old one, and what is drawn
// with those never reaches KWin (the first press after a KWin crash opened nothing).
void whenBack(std::function<void()> renew);
void settled();                    // the desktop has been there for a while
bool reconnecting();               // Qt is connecting anew at this moment: its windows are half taken down
void drawn();                      // a surface has drawn a frame (any thread)
}
