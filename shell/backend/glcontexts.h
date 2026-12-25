#pragma once
#include <QProcessEnvironment>

#include <cstddef>

// glcontexts.cpp puts its own eglCreateContext in front of EGL's (the executable's symbol wins), because each surface
// costs OpenGL contexts of 1-3 MB:
// - Qt Wayland makes a second context per window to draw client-side title bars. No Shelf surface has one: refused.
//   (Qt then says once per window that decorations won't be drawn; silenceDecorationWarning() drops that line.)
// - Mesa starts two helper threads with queues per context (mesa_glthread, GALLIUM_THREAD). A shell's few draw calls
//   gain nothing from them. The variables are set only while a context is being made, so apps the shell starts don't
//   inherit them (cleanForApps() for the one started in just that moment); values from outside win.
// - Mesa (zink on NVK, 26.3) loses 0.15-0.2 MB with every context that is destroyed while another one draws, and closed panels
//   give theirs up. So eglDestroyContext keeps up to kKeep of them, washed, for the next windows (which then open faster too);
//   one costs 1.6 MB. SHELF_GL_POOL=0: destroy them. docs/mesa-context-leak.md has the report for Mesa.
// SHELF_GL_CONTEXTS=0 leaves all of it to EGL; SHELF_MEMORY_SAVERS=0 does so here and in sharedfonts.cpp.
namespace GlContexts
{
inline constexpr std::size_t kKeep = 10;
inline constexpr char kNoThread[] = "f";   // GALLIUM_THREAD: Mesa's shortest "false", which nobody else writes

void silenceDecorationWarning();
// The environment for an app, without what a context being made at this moment put there: a game would run slower for it.
inline void cleanForApps(QProcessEnvironment &env)
{
    if (env.value(QStringLiteral("GALLIUM_THREAD")) != QLatin1StringView(kNoThread))
        return;   // (set first and taken out last)
    env.remove(QStringLiteral("GALLIUM_THREAD"));
    if (env.value(QStringLiteral("mesa_glthread")) == QLatin1StringView("false"))
        env.remove(QStringLiteral("mesa_glthread"));
}
}
