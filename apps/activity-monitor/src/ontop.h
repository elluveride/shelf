// Window > Keep CPU Windows on Top. A Wayland app can't ask for that itself: KWin's scripting does it, as its window menu would.
#pragma once

#include <QStringList>

namespace am {
void keepOnTop(const QStringList &titles, bool on);   // this app's windows with these titles; outside KWin nothing happens
}
