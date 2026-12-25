#pragma once

// At login the shell starts together with KWin and then waits about 0.7 s for KWin's first answer. Loading the graphics
// driver (EGL, zink, Vulkan: 0.2 s) and the font list happens meanwhile, in a thread, instead of after it.
namespace Prewarm
{
void start();     // before QGuiApplication
void release();   // the shell has its own driver connection: give this one back
int finish(int code);   // before every return from main(): leaving while the driver still loads in the thread crashes
}
