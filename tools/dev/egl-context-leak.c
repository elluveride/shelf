/* Mesa bug (zink on NVK, 26.3.1): a context that is destroyed while another one lives leaves heap behind. No window system, no
 * toolkit: surfaceless contexts that draw into a texture. docs/mesa-context-leak.md has the report.
 *   cc -O1 tools/dev/egl-context-leak.c -o /tmp/leak -lEGL && /tmp/leak [contexts that stay: 1] [programs per context: 6] [rounds: 200]
 * GALLIUM_DRIVER / MESA_LOADER_DRIVER_OVERRIDE choose another driver to compare with. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>

#define GL(f) __typeof__(&f) p_##f = (__typeof__(&f))eglGetProcAddress(#f)

static EGLDisplay display;

static double heap(void)
{
    struct mallinfo2 m = mallinfo2();
    return (double)(m.uordblks + m.hblkhd) / 1024;
}

static EGLContext make(void)
{
    static const EGLint attributes[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
    EGLContext c = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attributes);
    if (c == EGL_NO_CONTEXT) {
        fprintf(stderr, "no context: 0x%x\n", eglGetError());
        exit(1);
    }
    return c;
}

/* draws with `programs` different programs into a texture, and deletes every object again */
static void draw(EGLContext c, int programs)
{
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, c);
    GL(glCreateShader); GL(glShaderSource); GL(glCompileShader); GL(glCreateProgram); GL(glAttachShader); GL(glLinkProgram);
    GL(glUseProgram); GL(glDeleteShader); GL(glDeleteProgram); GL(glGenTextures); GL(glBindTexture); GL(glTexImage2D);
    GL(glGenFramebuffers); GL(glBindFramebuffer); GL(glFramebufferTexture2D); GL(glDrawArrays); GL(glFinish); GL(glDeleteTextures);
    GL(glDeleteFramebuffers); GL(glViewport); GL(glGenVertexArrays); GL(glBindVertexArray); GL(glDeleteVertexArrays);
    GLuint texture, target, array;
    p_glGenVertexArrays(1, &array);
    p_glBindVertexArray(array);
    p_glGenTextures(1, &texture);
    p_glBindTexture(GL_TEXTURE_2D, texture);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glGenFramebuffers(1, &target);
    p_glBindFramebuffer(GL_FRAMEBUFFER, target);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    p_glViewport(0, 0, 64, 64);
    for (int i = 0; i < programs; ++i) {
        char vertex[400], fragment[400];
        snprintf(vertex, sizeof vertex, "#version 300 es\nout vec2 at; void main() { at = vec2(gl_VertexID & 1, gl_VertexID >> 1);"
                 " gl_Position = vec4(at * %d.0 - 1.0, 0.0, 1.0); }", i + 2);
        snprintf(fragment, sizeof fragment, "#version 300 es\nprecision highp float; in vec2 at; out vec4 colour;"
                 " void main() { colour = vec4(at, sin(at.x * %d.0), 1.0); }", i + 1);
        const char *source[2] = {vertex, fragment};
        GLuint program = p_glCreateProgram();
        for (int k = 0; k < 2; ++k) {
            GLuint shader = p_glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
            p_glShaderSource(shader, 1, &source[k], NULL);
            p_glCompileShader(shader);
            p_glAttachShader(program, shader);
            p_glDeleteShader(shader);
        }
        p_glLinkProgram(program);
        p_glUseProgram(program);
        p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        p_glUseProgram(0);
        p_glDeleteProgram(program);
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glDeleteFramebuffers(1, &target);
    p_glDeleteTextures(1, &texture);
    p_glDeleteVertexArrays(1, &array);
    p_glFinish();
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
}

int main(int argc, char **argv)
{
    const int others = argc > 1 ? atoi(argv[1]) : 1, programs = argc > 2 ? atoi(argv[2]) : 6, rounds = argc > 3 ? atoi(argv[3]) : 200;
    EGLContext stay[16];
    display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (!eglInitialize(display, NULL, NULL) || !eglBindAPI(EGL_OPENGL_ES_API))
        return 1;
    for (int i = 0; i < others && i < 16; ++i)
        draw(stay[i] = make(), programs);
    double start = 0;
    for (int i = 0; i < rounds + 20; ++i) {
        if (i == 20)   /* the first ones fill caches */
            start = heap();
        EGLContext c = make();
        draw(c, programs);
        eglDestroyContext(display, c);
        if (i % 4 == 0 && others)
            draw(stay[0], programs);
    }
    printf("%d context(s) stay, %d programs: %.1f KB per destroyed context\n", others, programs, (heap() - start) / rounds);
    return 0;
}
