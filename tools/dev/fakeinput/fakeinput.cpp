// shelf-fakeinput: drive the pointer/keyboard of a (virtual) KWin session for tests, via org_kde_kwin_fake_input.
// KWin only offers that interface to non-sandboxed clients. Dev/test tool; not installed.
//
//   WAYLAND_DISPLAY=shot shelf-fakeinput CMD...
//     move X Y            absolute pointer position (logical px)
//     down [BTN] / up [BTN]   left (default), right, middle
//     click [BTN]
//     drag X1 Y1 X2 Y2 [STEPS]   press at 1, move in steps, release at 2
//     wait MS
//     stamp               prints CLOCK_MONOTONIC in ms (when the next event is sent)
//     key CODE            evdev keycode press+release (e.g. 1 = Esc)
//     keydown CODE / keyup CODE   hold/release a key (modifier chords: keydown 125 key 108 keyup 125)
//     wheel DY [N [MS]]   N vertical wheel events of DY (15 per notch; negative scrolls up), MS apart
// Commands run in order, e.g.:  move 400 300 wait 200 drag 400 300 700 60 20
#include "fake-input-client-protocol.h"

#include <linux/input-event-codes.h>
#include <wayland-client.h>

#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <chrono>

static org_kde_kwin_fake_input *fake = nullptr;
static uint32_t fakeVersion = 0;

static void global(void *, wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
{
    if (std::strcmp(iface, org_kde_kwin_fake_input_interface.name) == 0) {
        fakeVersion = version < 4 ? version : 4;
        fake = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(reg, name, &org_kde_kwin_fake_input_interface, fakeVersion));
    }
}
static void globalRemove(void *, wl_registry *, uint32_t) {}
static const wl_registry_listener registryListener = {global, globalRemove};

static uint32_t button(const char *s)
{
    if (!s || !std::strcmp(s, "left")) return BTN_LEFT;
    if (!std::strcmp(s, "right")) return BTN_RIGHT;
    if (!std::strcmp(s, "middle")) return BTN_MIDDLE;
    return BTN_LEFT;
}

int main(int argc, char **argv)
{
    wl_display *dpy = wl_display_connect(nullptr);
    if (!dpy) {
        std::fprintf(stderr, "shelf-fakeinput: cannot connect to the Wayland display\n");
        return 1;
    }
    wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &registryListener, nullptr);
    wl_display_roundtrip(dpy);
    if (!fake || fakeVersion < 3) {
        std::fprintf(stderr, "shelf-fakeinput: org_kde_kwin_fake_input v3+ not offered (sandboxed?)\n");
        return 1;
    }
    org_kde_kwin_fake_input_authenticate(fake, "shelf-fakeinput", "Shelf UI tests");

    auto flush = [&] { wl_display_roundtrip(dpy); };
    flush();   // the device exists from here on, also when the first command is a wait
    auto sleepMs = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
    auto move = [&](double x, double y) {
        org_kde_kwin_fake_input_pointer_motion_absolute(fake, wl_fixed_from_double(x), wl_fixed_from_double(y));
        flush();
    };
    auto btn = [&](uint32_t b, bool down) {
        org_kde_kwin_fake_input_button(fake, b, down ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED);
        flush();
    };

    for (int i = 1; i < argc; ++i) {
        const std::string c = argv[i];
        auto num = [&](double def = 0) { return i + 1 < argc ? std::atof(argv[++i]) : def; };
        auto opt = [&]() -> const char * {
            if (i + 1 < argc && (!std::strcmp(argv[i + 1], "left") || !std::strcmp(argv[i + 1], "right") || !std::strcmp(argv[i + 1], "middle")))
                return argv[++i];
            return nullptr;
        };
        if (c == "move") { double x = num(), y = num(); move(x, y); }
        else if (c == "down") btn(button(opt()), true);
        else if (c == "up") btn(button(opt()), false);
        else if (c == "click") { uint32_t b = button(opt()); btn(b, true); sleepMs(40); btn(b, false); }
        else if (c == "wait") sleepMs(int(num(100)));
        else if (c == "stamp") {
            timespec t{};
            clock_gettime(CLOCK_MONOTONIC, &t);
            std::printf("%.3f\n", t.tv_sec * 1e3 + t.tv_nsec / 1e6);
            std::fflush(stdout);
        }
        else if (c == "key") {
            if (fakeVersion < 4) { std::fprintf(stderr, "key needs fake_input v4\n"); return 1; }
            uint32_t k = uint32_t(num());
            org_kde_kwin_fake_input_keyboard_key(fake, k, WL_KEYBOARD_KEY_STATE_PRESSED); flush();
            sleepMs(30);
            org_kde_kwin_fake_input_keyboard_key(fake, k, WL_KEYBOARD_KEY_STATE_RELEASED); flush();
        } else if (c == "keydown" || c == "keyup") {   // hold modifiers: keydown 125 key 108 keyup 125 (Meta+Down)
            if (fakeVersion < 4) { std::fprintf(stderr, "key needs fake_input v4\n"); return 1; }
            uint32_t k = uint32_t(num());
            org_kde_kwin_fake_input_keyboard_key(fake, k, c == "keydown" ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);
            flush();
        } else if (c == "wheel") {   // wheel DY [N [MS]]: N vertical axis events of DY (15 = one notch down), MS apart
            double dy = num(15);
            int n = (i + 1 < argc && std::strspn(argv[i + 1], "0123456789") == std::strlen(argv[i + 1])) ? int(num(1)) : 1;
            int ms = (i + 1 < argc && std::strspn(argv[i + 1], "0123456789") == std::strlen(argv[i + 1])) ? int(num(16)) : 16;
            for (int s = 0; s < n; ++s) {
                org_kde_kwin_fake_input_axis(fake, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_double(dy));
                flush();
                sleepMs(ms);
            }
        } else if (c == "drag") {
            double x1 = num(), y1 = num(), x2 = num(), y2 = num();
            int steps = (i + 1 < argc && std::strspn(argv[i + 1], "0123456789") == std::strlen(argv[i + 1])) ? int(num(20)) : 20;
            move(x1, y1); sleepMs(60);
            btn(BTN_LEFT, true); sleepMs(80);
            for (int s = 1; s <= steps; ++s) {
                move(x1 + (x2 - x1) * s / steps, y1 + (y2 - y1) * s / steps);
                sleepMs(16);
            }
            sleepMs(120);
            btn(BTN_LEFT, false);
        } else {
            std::fprintf(stderr, "shelf-fakeinput: unknown command %s\n", c.c_str());
            return 2;
        }
    }
    flush();
    wl_display_disconnect(dpy);
    return 0;
}
