// shelf-roomclient: a window that says which sizes it is given, for tools/dev/fullscreen-stays.py. Dev/test tool; not installed.
//   shelf-roomclient wayland|x11 TITLE APP_ID [full] [insist WxH] [slow MS]
// full: starts in full screen. insist: answers each full-screen size with its own (Wayland), or takes it back (X11).
// slow: takes that long to draw a new size. On stdin: "f" full screen, "n" back, "q" quits.
// On stdout: "size W H full|normal" for each size asked for, "drawn W H" for each one drawn.
// The picture: a red line of 2 px along all four edges, so that a missing edge shows in a capture.
#define _GNU_SOURCE
#include "xdg-shell-client-protocol.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

static int insistW, insistH, slow;
static int width = 700, height = 420, full, askW, askH, askFull, drawnW, drawnH;

static void say(const char *what, int w, int h, const char *more)
{
    printf("%s %d %d%s\n", what, w, h, more);
    fflush(stdout);
}

static void paint(unsigned *p, int w, int h)
{
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            p[y * w + x] = x < 2 || y < 2 || x >= w - 2 || y >= h - 2 ? 0xffff0000 : 0xff3a6ea5;
}

// ---- Wayland
static struct wl_display *dpy;
static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct xdg_wm_base *base;
static struct wl_surface *surface;
static struct xdg_toplevel *top;

static void drop(void *d, struct wl_buffer *b) { (void)d; wl_buffer_destroy(b); }
static const struct wl_buffer_listener bufferL = {drop};

static void draw(int w, int h)
{
    int fd = memfd_create("room", 0);
    size_t n = (size_t)w * h * 4;
    if (ftruncate(fd, n)) exit(2);
    unsigned *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    paint(p, w, h);
    munmap(p, n);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, n);
    struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
    wl_buffer_add_listener(b, &bufferL, NULL);
    wl_shm_pool_destroy(pool);
    close(fd);
    wl_surface_attach(surface, b, 0, 0);
    wl_surface_damage_buffer(surface, 0, 0, w, h);
    say("drawn", w, h, "");
}

static void configure(void *d, struct xdg_surface *s, uint32_t serial)
{
    (void)d;
    if (askW > 0) { width = askW; height = askH; }
    full = askFull;
    if (full && insistW) { width = insistW; height = insistH; }
    if (slow) usleep(slow * 1000);
    xdg_surface_ack_configure(s, serial);
    if (width != drawnW || height != drawnH) draw(drawnW = width, drawnH = height);
    wl_surface_commit(surface);
}
static const struct xdg_surface_listener surfaceL = {configure};

static void size(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *states)
{
    (void)d; (void)t;
    askW = w; askH = h; askFull = 0;
    uint32_t *s;
    wl_array_for_each(s, states) if (*s == XDG_TOPLEVEL_STATE_FULLSCREEN) askFull = 1;
    say("size", w, h, askFull ? " full" : " normal");
}
static void closed(void *d, struct xdg_toplevel *t) { (void)d; (void)t; exit(0); }
static void bounds(void *d, struct xdg_toplevel *t, int32_t w, int32_t h) { (void)d; (void)t; (void)w; (void)h; }
static void caps(void *d, struct xdg_toplevel *t, struct wl_array *c) { (void)d; (void)t; (void)c; }
static const struct xdg_toplevel_listener topL = {size, closed, bounds, caps};
static void ping(void *d, struct xdg_wm_base *b, uint32_t s) { (void)d; xdg_wm_base_pong(b, s); }
static const struct xdg_wm_base_listener baseL = {ping};

static void global(void *d, struct wl_registry *r, uint32_t name, const char *i, uint32_t v)
{
    (void)d; (void)v;
    if (!strcmp(i, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    if (!strcmp(i, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
    if (!strcmp(i, "xdg_wm_base")) base = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
}
static void gone(void *d, struct wl_registry *r, uint32_t name) { (void)d; (void)r; (void)name; }
static const struct wl_registry_listener registryL = {global, gone};

static int wayland(const char *title, const char *app, int start)
{
    if (!(dpy = wl_display_connect(NULL))) return 1;
    struct wl_registry *r = wl_display_get_registry(dpy);
    wl_registry_add_listener(r, &registryL, NULL);
    wl_display_roundtrip(dpy);
    xdg_wm_base_add_listener(base, &baseL, NULL);
    surface = wl_compositor_create_surface(comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(base, surface);
    xdg_surface_add_listener(xs, &surfaceL, NULL);
    top = xdg_surface_get_toplevel(xs);
    xdg_toplevel_add_listener(top, &topL, NULL);
    xdg_toplevel_set_title(top, title);
    xdg_toplevel_set_app_id(top, app);
    if (start) xdg_toplevel_set_fullscreen(top, NULL);
    wl_surface_commit(surface);
    struct pollfd fds[2] = {{wl_display_get_fd(dpy), POLLIN, 0}, {0, POLLIN, 0}};
    for (;;) {
        wl_display_dispatch_pending(dpy);
        wl_display_flush(dpy);
        if (poll(fds, 2, -1) < 0) return 1;
        if (fds[0].revents && wl_display_dispatch(dpy) < 0) return 1;
        char c;
        if (fds[1].revents) {
            if (read(0, &c, 1) != 1 || c == 'q') return 0;
            if (c == 'f') xdg_toplevel_set_fullscreen(top, NULL);
            if (c == 'n') xdg_toplevel_unset_fullscreen(top);
        }
    }
}

// ---- X11
static int x11(const char *title, const char *app, int start)
{
    Display *x = XOpenDisplay(NULL);
    if (!x) return 1;
    Window root = DefaultRootWindow(x), w = XCreateSimpleWindow(x, root, 200, 150, width, height, 0, 0, 0x3a6ea5);
    Atom state = XInternAtom(x, "_NET_WM_STATE", 0), fs = XInternAtom(x, "_NET_WM_STATE_FULLSCREEN", 0);
    XClassHint hint = {(char *)app, (char *)app};
    XSetClassHint(x, w, &hint);
    XStoreName(x, w, title);
    if (start) XChangeProperty(x, w, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&fs, 1);
    XSelectInput(x, w, StructureNotifyMask | ExposureMask | PropertyChangeMask);
    XMapWindow(x, w);
    GC gc = XCreateGC(x, w, 0, NULL);
    XSetForeground(x, gc, 0xff0000);
    int cw = 0, ch = 0;
    struct pollfd fds[2] = {{ConnectionNumber(x), POLLIN, 0}, {0, POLLIN, 0}};
    for (;;) {
        while (XPending(x)) {
            XEvent e;
            XNextEvent(x, &e);
            if (e.type == PropertyNotify && e.xproperty.atom == state) {
                Atom type, *a = NULL; int format; unsigned long n = 0, left;
                XGetWindowProperty(x, w, state, 0, 32, 0, XA_ATOM, &type, &format, &n, &left, (unsigned char **)&a);
                full = 0;
                for (unsigned long i = 0; i < n; ++i) full |= a[i] == fs;
                if (a) XFree(a);
            }
            if (e.type == ConfigureNotify && (e.xconfigure.width != cw || e.xconfigure.height != ch)) {
                cw = e.xconfigure.width; ch = e.xconfigure.height;
                if (slow) usleep(slow * 1000);
                say("size", cw, ch, full ? " full" : " normal");
                if (insistW && cw >= insistW && ch < insistH) XMoveResizeWindow(x, w, 0, 0, insistW, insistH);
            }
            if (e.type == Expose || e.type == ConfigureNotify) {
                XClearWindow(x, w);
                XFillRectangle(x, w, gc, 0, 0, cw, 2); XFillRectangle(x, w, gc, 0, ch - 2, cw, 2);
                XFillRectangle(x, w, gc, 0, 0, 2, ch); XFillRectangle(x, w, gc, cw - 2, 0, 2, ch);
            }
        }
        XFlush(x);
        if (poll(fds, 2, -1) < 0) return 1;
        char c;
        if (fds[1].revents) {
            if (read(0, &c, 1) != 1 || c == 'q') return 0;
            XEvent e = {.xclient = {.type = ClientMessage, .window = w, .message_type = state, .format = 32}};
            e.xclient.data.l[0] = c == 'f';
            e.xclient.data.l[1] = fs;
            e.xclient.data.l[3] = 1;
            XSendEvent(x, root, 0, SubstructureNotifyMask | SubstructureRedirectMask, &e);
        }
    }
}

int main(int argc, char **argv)
{
    int start = 0;
    if (argc < 4) return 2;
    for (int i = 4; i < argc; ++i) {
        if (!strcmp(argv[i], "full")) start = 1;
        if (!strcmp(argv[i], "insist") && ++i < argc) sscanf(argv[i], "%dx%d", &insistW, &insistH);
        if (i < argc && !strcmp(argv[i], "slow") && ++i < argc) slow = atoi(argv[i]);
    }
    return strcmp(argv[1], "x11") ? wayland(argv[2], argv[3], start) : x11(argv[2], argv[3], start);
}
