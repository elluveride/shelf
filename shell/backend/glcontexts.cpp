#include "glcontexts.h"

#include <EGL/egl.h>

#include <QByteArray>
#include <QLoggingCategory>
#include <QString>

#include <dlfcn.h>

#include <mutex>

namespace {

struct Setting {
    const char *name, *value;
    bool ours = false;
    void set() { ours = !qEnvironmentVariableIsSet(name) && qputenv(name, value); }
    void unset() const { if (ours) qunsetenv(name); }
};

QtMessageHandler s_next = nullptr;

} // namespace

extern "C" __attribute__((visibility("default"))) EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share, const EGLint *attributes)
{
    static const auto original = reinterpret_cast<decltype(&eglCreateContext)>(dlsym(RTLD_NEXT, "eglCreateContext"));
    static std::mutex mutex;   // several render threads start at once
    static thread_local EGLContext last = EGL_NO_CONTEXT;
    if (!original)
        return EGL_NO_CONTEXT;
    // QWaylandGLContext makes the title bar's context right after the window's own, on the same thread, shared with it
    if (share != EGL_NO_CONTEXT && share == last)
        return EGL_NO_CONTEXT;
    const std::lock_guard lock(mutex);
    Setting glThread{"mesa_glthread", "false"}, driverThread{"GALLIUM_THREAD", "0"};
    glThread.set();
    driverThread.set();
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
