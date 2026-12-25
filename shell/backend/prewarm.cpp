#include "prewarm.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <fontconfig/fontconfig.h>

#include <chrono>
#include <semaphore>
#include <thread>
#include <unistd.h>
#include <utility>

static std::counting_semaphore<8> s_done{0};
static std::counting_semaphore<8> s_ended{0};
static int s_running = 0;   // main thread only

void Prewarm::start()
{
    s_running = 2;
    // detached: a driver that hangs must not hold up the shell
    std::thread([] {
        EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        const bool up = d != EGL_NO_DISPLAY && eglInitialize(d, nullptr, nullptr);
        // kept open until the shell's own connection is there: the driver would unload what both share
        (void)s_done.try_acquire_for(std::chrono::seconds(20));
        if (up)
            eglTerminate(d);
        eglReleaseThread();
        s_ended.release();
    }).detach();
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
