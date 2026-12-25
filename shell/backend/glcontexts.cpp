#include "glcontexts.h"

#include <EGL/egl.h>
#include <GLES3/gl32.h>

#include <QByteArray>
#include <QLoggingCategory>
#include <QScopeGuard>
#include <QString>

#include <dlfcn.h>

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct Setting {
    const char *name, *value;
    bool ours = false;
    void set() { ours = !qEnvironmentVariableIsSet(name) && qputenv(name, value); }
    void unset() const { if (ours) qunsetenv(name); }
};

QtMessageHandler s_next = nullptr;

template<typename F> F systemFunction(const char *name)
{
    if (void *f = dlsym(RTLD_NEXT, name))
        return reinterpret_cast<F>(f);
    // libEGL came in with a plugin only, where RTLD_NEXT doesn't look
    void *egl = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL);
    return egl ? reinterpret_cast<F>(dlsym(egl, name)) : nullptr;
}
#define EGL_SYSTEM(f) systemFunction<decltype(&f)>(#f)

bool switchedOff()
{
    const auto zero = [](const char *name) { const char *v = std::getenv(name); return v && *v == '0'; };
    return zero("SHELF_GL_CONTEXTS") || zero("SHELF_MEMORY_SAVERS");
}

// What a context was made with: only one made the same way can stand in for it.
struct Made {
    EGLDisplay display;
    EGLConfig config;
    std::vector<EGLint> attributes;
    bool operator==(const Made &) const = default;
};

std::vector<EGLint> listed(const EGLint *a)
{
    std::vector<EGLint> r;
    for (; a && *a != EGL_NONE; a += 2)
        r.insert(r.end(), {a[0], a[1]});
    return r;
}

// Closed windows' contexts, for the next window (glcontexts.h).
struct Pool {
    std::mutex mutex;
    std::unordered_map<EGLContext, Made> alive;   // ours that nothing shares with
    std::vector<EGLContext> idle;
};
Pool &pool() { static auto *p = new Pool; return *p; }   // never destroyed: render threads may outlive static objects

// With `context` current, on whatever thread this is and without a surface: does it still work (the graphics card may
// have been reset)? With `wash` it also becomes as good as new: Qt has deleted its objects, but what it had switched on
// is still on.
bool usable(EGLDisplay display, EGLContext context, bool wash)
{
    static const auto makeCurrent = EGL_SYSTEM(eglMakeCurrent);
    static const auto current = EGL_SYSTEM(eglGetCurrentContext);
    static const auto address = EGL_SYSTEM(eglGetProcAddress);
    if (!makeCurrent || !current || !address || current() != EGL_NO_CONTEXT
        || !makeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context))
        return false;
    const auto undo = qScopeGuard([&] { makeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); });
#define GL(f) static const auto f = reinterpret_cast<decltype(&::f)>(address(#f)); if (!f) return false
    GL(glGetError); GL(glGetIntegerv); GL(glDisable); GL(glActiveTexture); GL(glBindTexture); GL(glBindSampler);
    GL(glBindVertexArray); GL(glDisableVertexAttribArray); GL(glVertexAttribDivisor); GL(glBindBuffer); GL(glUseProgram);
    GL(glBindFramebuffer); GL(glBindRenderbuffer); GL(glColorMask); GL(glDepthMask); GL(glStencilMask); GL(glClearColor);
    GL(glClearDepthf); GL(glClearStencil); GL(glBlendFunc); GL(glBlendEquation); GL(glDepthFunc); GL(glCullFace); GL(glFrontFace);
    GL(glPixelStorei); GL(glLineWidth); GL(glPolygonOffset); GL(glStencilFunc); GL(glStencilOp); GL(glFinish);
    GL(glGenTextures); GL(glTexImage2D); GL(glGenFramebuffers); GL(glFramebufferTexture2D); GL(glClear); GL(glDeleteFramebuffers);
    GL(glDeleteTextures);
#undef GL
    static const auto resetStatus = reinterpret_cast<decltype(&::glGetGraphicsResetStatus)>(address("glGetGraphicsResetStatus"));
    if (resetStatus && resetStatus() != GL_NO_ERROR)
        return false;
    if (!wash)
        return true;
    for (const GLenum what : {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_POLYGON_OFFSET_FILL,
                              GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_PRIMITIVE_RESTART_FIXED_INDEX, GL_RASTERIZER_DISCARD})
        glDisable(what);
    GLint units = 0, attributes = 0;
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units);
    for (GLint i = qMin(units, 32) - 1; i >= 0; --i) {
        glActiveTexture(GLenum(GL_TEXTURE0 + i));
        for (const GLenum target : {GL_TEXTURE_2D, GL_TEXTURE_3D, GL_TEXTURE_CUBE_MAP, GL_TEXTURE_2D_ARRAY})
            glBindTexture(target, 0);
        glBindSampler(GLuint(i), 0);
    }
    glBindVertexArray(0);
    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &attributes);
    for (GLuint i = 0; i < GLuint(attributes); ++i) {
        glDisableVertexAttribArray(i);
        glVertexAttribDivisor(i, 0);
    }
    for (const GLenum target : {GL_ARRAY_BUFFER, GL_ELEMENT_ARRAY_BUFFER, GL_UNIFORM_BUFFER, GL_PIXEL_PACK_BUFFER, GL_PIXEL_UNPACK_BUFFER,
                                GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER})
        glBindBuffer(target, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(~0u);
    glClearColor(0, 0, 0, 0);
    glClearDepthf(1);
    glClearStencil(0);
    glBlendFunc(GL_ONE, GL_ZERO);
    glBlendEquation(GL_FUNC_ADD);
    glDepthFunc(GL_LESS);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glStencilFunc(GL_ALWAYS, 0, ~0u);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glPolygonOffset(0, 0);
    glLineWidth(1);
    for (const auto &[name, value] : {std::pair{GL_UNPACK_ALIGNMENT, 4}, {GL_PACK_ALIGNMENT, 4}, {GL_UNPACK_ROW_LENGTH, 0}, {GL_UNPACK_SKIP_ROWS, 0},
                                      {GL_UNPACK_SKIP_PIXELS, 0}, {GL_PACK_ROW_LENGTH, 0}, {GL_PACK_SKIP_ROWS, 0}, {GL_PACK_SKIP_PIXELS, 0}})
        glPixelStorei(GLenum(name), value);
    while (glGetError() != GL_NO_ERROR) { }
    // The driver shows a window's last frame from a thread of its own: a job that this thread's work before it queues. Destroying
    // the context waits for that, and Qt destroys the window next: a frame that comes after ends the connection to KWin,
    // and with it the shell. glFinish waits for work, not for frames; but what is drawn after a frame is done after it. The
    // second time: the frame's job may only be queued when the first is under way.
    GLuint texture = 0, target = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &target);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    for (int i = 0; i < 2; ++i) {
        glClear(GL_COLOR_BUFFER_BIT);
        glFinish();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &target);
    glDeleteTextures(1, &texture);
    return true;
}

EGLContext takeIdle(const Made &wanted)
{
    for (;;) {
        EGLContext c = EGL_NO_CONTEXT;
        {
            const std::lock_guard lock(pool().mutex);
            auto &idle = pool().idle;
            const auto it = std::find_if(idle.rbegin(), idle.rend(), [&](EGLContext c) { return pool().alive.at(c) == wanted; });
            if (it == idle.rend())
                return EGL_NO_CONTEXT;
            c = *it;
            idle.erase(std::next(it).base());
        }
        if (usable(wanted.display, c, false))
            return c;
        static const auto destroy = EGL_SYSTEM(eglDestroyContext);
        {
            const std::lock_guard lock(pool().mutex);
            pool().alive.erase(c);
        }
        if (destroy)
            destroy(wanted.display, c);
    }
}

bool poolOff()
{
    static const bool off = switchedOff() || qgetenv("SHELF_GL_POOL") == "0";
    return off;
}

} // namespace

extern "C" __attribute__((visibility("default"))) EGLBoolean eglDestroyContext(EGLDisplay display, EGLContext context)
{
    static const auto original = EGL_SYSTEM(eglDestroyContext);
    static const auto makeCurrent = EGL_SYSTEM(eglMakeCurrent);
    static const auto current = EGL_SYSTEM(eglGetCurrentContext);
    if (!poolOff() && makeCurrent && current) {
        bool keep = false;
        {
            const std::lock_guard lock(pool().mutex);
            const auto it = pool().alive.find(context);
            keep = it != pool().alive.end() && it->second.display == display && pool().idle.size() < GlContexts::kKeep;
        }
        if (keep && current() == context)
            makeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        keep = keep && usable(display, context, true);
        const std::lock_guard lock(pool().mutex);
        if (keep) {
            pool().idle.push_back(context);
            return EGL_TRUE;
        }
        pool().alive.erase(context);
    }
    return original ? original(display, context) : EGL_FALSE;
}

extern "C" __attribute__((visibility("default"))) EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share, const EGLint *attributes)
{
    static const auto original = EGL_SYSTEM(eglCreateContext);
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
    const bool ours = share == EGL_NO_CONTEXT && !poolOff();
    if (share != EGL_NO_CONTEXT && !poolOff()) {   // what it holds may stay in use after it: never for another window
        const std::lock_guard lock(pool().mutex);
        pool().alive.erase(share);
    }
    const Made made{display, config, ours ? listed(attributes) : std::vector<EGLint>()};
    if (ours) {
        last = takeIdle(made);
        if (last != EGL_NO_CONTEXT)
            return last;
    }
    const std::lock_guard lock(mutex);
    Setting glThread{"mesa_glthread", "false"}, driverThread{"GALLIUM_THREAD", GlContexts::kNoThread};
    driverThread.set();
    glThread.set();
    last = original(display, config, share, attributes);
    glThread.unset();
    driverThread.unset();
    if (ours && last != EGL_NO_CONTEXT) {
        const std::lock_guard lock(pool().mutex);
        pool().alive.insert_or_assign(last, made);
    }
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
