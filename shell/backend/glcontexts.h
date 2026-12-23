#pragma once

// glcontexts.cpp puts its own eglCreateContext in front of EGL's (the executable's symbol wins), because each surface
// costs OpenGL contexts of 1-3 MB:
// - Qt Wayland makes a second context per window to draw client-side title bars. No Shelf surface has one: refused.
//   (Qt then says once per window that decorations won't be drawn; silenceDecorationWarning() drops that line.)
// - Mesa starts two helper threads with queues per context (mesa_glthread, GALLIUM_THREAD). A shell's few draw calls
//   gain nothing from them. The variables are set only while a context is being made, so apps the shell starts don't
//   inherit them; values from outside win.
namespace GlContexts
{
void silenceDecorationWarning();
}
