#include "prewarm.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <fontconfig/fontconfig.h>

#include <chrono>
#include <semaphore>
#include <thread>

static std::binary_semaphore s_done{0};

void Prewarm::start()
{
    // detached: a driver that hangs must not hold up the shell or its exit
    std::thread([] {
        EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        const bool up = d != EGL_NO_DISPLAY && eglInitialize(d, nullptr, nullptr);
        // kept open until the shell's own connection is there: the driver would unload what both share
        (void)s_done.try_acquire_for(std::chrono::seconds(20));
        if (up)
            eglTerminate(d);
        eglReleaseThread();
    }).detach();
    std::thread([] { FcInit(); }).detach();
}

void Prewarm::release() { s_done.release(); }
