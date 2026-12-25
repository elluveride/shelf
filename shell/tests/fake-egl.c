/* Stands in for libEGL in tst_glcontexts: every context is a new number, and it notes what Mesa would have read. */
#include <stdlib.h>
#include <string.h>

long fake_made = 0;
int fake_fail = 0, fake_threads_off = 0;
int fake_destroyed = 0, fake_lost = 0, fake_finished = 0;
static _Thread_local void *current = 0;

void *eglCreateContext(void *display, void *config, void *share, const int *attributes)
{
    (void)display; (void)config; (void)share; (void)attributes;
    const char *a = getenv("mesa_glthread"), *b = getenv("GALLIUM_THREAD");
    fake_threads_off = a && !strcmp(a, "false") && b && !strcmp(b, "f");
    return fake_fail ? 0 : (void *)(++fake_made);
}

unsigned eglDestroyContext(void *display, void *context)
{
    (void)display; (void)context;
    __atomic_fetch_add(&fake_destroyed, 1, __ATOMIC_SEQ_CST);
    return 1;
}

unsigned eglMakeCurrent(void *display, void *draw, void *read, void *context)
{
    (void)display; (void)draw; (void)read;
    current = context;
    return 1;
}

void *eglGetCurrentContext(void) { return current; }

static unsigned nothing(void) { return 0; }   /* also glGetError: no error */
static unsigned status(void) { return fake_lost ? 0x8253 : 0; }
static void finish(void) { __atomic_fetch_add(&fake_finished, 1, __ATOMIC_SEQ_CST); }
static void integer(unsigned what, int *value) { (void)what; *value = 16; }

void *eglGetProcAddress(const char *name)
{
    if (!strcmp(name, "glGetIntegerv"))
        return (void *)integer;
    if (!strcmp(name, "glGetGraphicsResetStatus"))
        return (void *)status;
    if (!strcmp(name, "glFinish"))
        return (void *)finish;
    return (void *)nothing;
}
