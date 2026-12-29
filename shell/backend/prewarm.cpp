#include "prewarm.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <semaphore>
#include <string_view>
#include <thread>
#include <unistd.h>
#include <utility>

namespace fs = std::filesystem;

static std::counting_semaphore<8> s_done{0};
static std::counting_semaphore<8> s_ended{0};
static int s_running = 0;   // main thread only

bool Prewarm::hasRenderer(const char *drm)
{
    static constexpr std::array<std::string_view, 5> mesa{"amdgpu", "radeon", "i915", "xe", "nouveau"};
    std::error_code e;
    int nodes = 0;
    for (const fs::directory_entry &node : fs::directory_iterator(drm, e)) {
        if (!node.path().filename().string().starts_with("renderD"))
            continue;
        ++nodes;
        std::error_code none;
        if (std::ranges::find(mesa, fs::read_symlink(node.path() / "device/driver", none).filename().string()) == mesa.end())
            return false;
    }
    return nodes > 0;
}

// Whether this process has a graphics card itself open (card0), not only its renderer (renderD128)
static bool holdsCard()
{
    std::error_code e;
    for (const fs::directory_entry &fd : fs::directory_iterator("/proc/self/fd", e)) {
        std::error_code closed;
        if (fs::read_symlink(fd.path(), closed).string().starts_with("/dev/dri/card"))
            return true;
    }
    return false;
}

void Prewarm::start()
{
    s_running = 1;
    // detached: a driver that hangs must not hold up the shell
    if (hasRenderer("/sys/class/drm")) {
        ++s_running;
        std::thread([] {
            EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
            const bool up = d != EGL_NO_DISPLAY && eglInitialize(d, nullptr, nullptr);
            // a driver Mesa can't use after all: give the card back at once, KWin asks for it again every 0.1 s
            if (up && holdsCard()) {
                eglTerminate(d);
                eglReleaseThread();
                s_ended.release();
                return;
            }
            // kept open until the shell's own connection is there: the driver would unload what both share
            (void)s_done.try_acquire_for(std::chrono::seconds(20));
            if (up)
                eglTerminate(d);
            eglReleaseThread();
            s_ended.release();
        }).detach();
    }
    std::thread([] {
        FcInit();
        s_ended.release();
    }).detach();
}

void Prewarm::release()
{
    static bool once = false;
    if (!std::exchange(once, true))
        s_done.release();
}

int Prewarm::finish(int code)
{
    release();
    for (; s_running > 0; --s_running)
        if (!s_ended.try_acquire_for(std::chrono::seconds(3)))
            _exit(code);   // stuck in the driver: nothing may be torn down under it
    return code;
}
