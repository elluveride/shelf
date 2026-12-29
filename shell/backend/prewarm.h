#pragma once

// At login the shell starts together with KWin and then waits about 0.7 s for KWin's first answer. Loading the graphics
// driver (EGL, zink, Vulkan: 0.2 s) and the font list happens meanwhile, in a thread, instead of after it.
//
// Only where Mesa has a renderer for every card. Without one (virtual machines, NVIDIA's own driver) Mesa's software drawing opens the
// card itself, and the first to open a card while no display server runs is its master: KWin then can't have it, waits six seconds
// and goes on without a screen. A black desktop, at every login (tools/dev/vm/, docs/vm-tests.md).
namespace Prewarm
{
bool hasRenderer(const char *drm);   // /sys/class/drm: there is a render node, and all belong to kernel drivers Mesa draws with
void start();     // before QGuiApplication
void release();   // the shell has its own driver connection: give this one back
int finish(int code);   // before every return from main(): leaving while the driver still loads in the thread crashes
}
