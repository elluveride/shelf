#include "glcontexts.h"

#include <EGL/egl.h>

#include <QByteArray>
#include <QLoggingCategory>
#include <QString>

#include <dlfcn.h>

#include <cstdlib>
#include <mutex>
#include <utility>

namespace {

struct Setting {
    const char *name, *value;
    bool ours = false;
    void set() { ours = !qEnvironmentVariableIsSet(name) && qputenv(name, value); }
    void unset() const { if (ours) qunsetenv(name); }
};

QtMessageHandler s_next = nullptr;

decltype(&eglCreateContext) systemFunction()
{
    if (void *f = dlsym(RTLD_NEXT, "eglCreateContext"))
        return reinterpret_cast<decltype(&eglCreateContext)>(f);
    // libEGL came in with a plugin only, where RTLD_NEXT doesn't look
    void *egl = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL);
    return egl ? reinterpret_cast<decltype(&eglCreateContext)>(dlsym(egl, "eglCreateContext")) : nullptr;
}

bool switchedOff()
{
    const auto zero = [](const char *name) { const char *v = std::getenv(name); return v && *v == '0'; };
    return zero("SHELF_GL_CONTEXTS") || zero("SHELF_MEMORY_SAVERS");
}

} // namespace

extern "C" __attribute__((visibility("default"))) EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share, const EGLint *attributes)
{
    static const auto original = systemFunction();
    static const bool off = switchedOff();
    static std::mutex mutex;   // several render threads start at once
    static thread_local EGLContext last = EGL_NO_CONTEXT;
    if (!original)
        return EGL_NO_CONTEXT;
    if (off)
        return original(display, config, share, attributes);
    // QWaylandGLContext makes the title bar's context right after the window's own, on the same thread, shared with it
    // (only that one: a later context shared with it is somebody's real one)
    if (const EGLContext window = std::exchange(last, EGL_NO_CONTEXT); share != EGL_NO_CONTEXT && share == window)
        return EGL_NO_CONTEXT;
    const std::lock_guard lock(mutex);
    Setting glThread{"mesa_glthread", "false"}, driverThread{"GALLIUM_THREAD", GlContexts::kNoThread};
    driverThread.set();
    glThread.set();
    last = original(display, config, share, attributes);
    glThread.unset();
    driverThread.unset();
    return last;
}

void GlContexts::silenceDecorationWarning()
{
    s_next = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &text) {
        if (type == QtWarningMsg && text.contains(QLatin1String("Failed to create the decorations EGLContext")))
            return;
        if (s_next)
            s_next(type, context, text);
    });
}
