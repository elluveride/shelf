/* Stands in for libEGL in tst_glcontexts: every context is a new number, and it notes what Mesa would have read. */
#include <stdlib.h>
#include <string.h>

long fake_made = 0;
int fake_fail = 0, fake_threads_off = 0;

void *eglCreateContext(void *display, void *config, void *share, const int *attributes)
{
    (void)display; (void)config; (void)share; (void)attributes;
    const char *a = getenv("mesa_glthread"), *b = getenv("GALLIUM_THREAD");
    fake_threads_off = a && !strcmp(a, "false") && b && !strcmp(b, "f");
    return fake_fail ? 0 : (void *)(++fake_made);
}
