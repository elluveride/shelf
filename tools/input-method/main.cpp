// PROTOTYPE (docs/input-method.md): macOS's accents of a held key in apps that aren't Shelf's, as a zwp_input_method_v1 client.
// KWin starts it from kwinrc [Wayland] InputMethod and hands it a private connection (WAYLAND_SOCKET).
//
// With the keyboard grabbed every key of the focused field comes here first and is passed on at once. Only for a held letter
// it does more: the app is told the key went up (so that it stops repeating), and the popover shows. It is not shown when the
// app doesn't say what stands before the caret (terminals, games) and in password fields.
//
// SHELF_IM_LOG=1 prints how long keys take here. SHELF_IM_CRASH_KEY=<code> makes that key abort it, for the crash test.
#include "accents.h"
#include "choicepopover.h"
#include "input-method-client.h"
#include "shelf_tokens.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QPainter>
#include <QSocketNotifier>
#include <QTimer>

#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr int kHoldMs = 350;   // before the app starts to repeat: GTK 3 does after 500 ms, whatever KWin says

struct Buffer {
    wl_buffer *buffer = nullptr;
    void *data = nullptr;
    size_t size = 0;
    ~Buffer()
    {
        if (buffer) wl_buffer_destroy(buffer);
        if (data) munmap(data, size);
    }
};

class Method
{
public:
    wl_compositor *compositor = nullptr;
    wl_shm *shm = nullptr;
    zwp_input_method_v1 *method = nullptr;
    zwp_input_panel_v1 *panel = nullptr;
    wl_display *display = nullptr;

    void start()
    {
        static const zwp_input_method_v1_listener l{
            [](void *d, zwp_input_method_v1 *, zwp_input_method_context_v1 *c) { static_cast<Method *>(d)->activate(c); },
            [](void *d, zwp_input_method_v1 *, zwp_input_method_context_v1 *c) { static_cast<Method *>(d)->deactivate(c); }};
        zwp_input_method_v1_add_listener(method, &l, this);
        m_xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        m_hold.setSingleShot(true);
        QObject::connect(&m_hold, &QTimer::timeout, [this] { held(); });
    }

private:
    void activate(zwp_input_method_context_v1 *c)
    {
        if (m_context) deactivate(m_context);
        m_context = c;
        m_text.clear();
        m_cursor = 0;
        m_secret = false;
        static const zwp_input_method_context_v1_listener l{
            [](void *d, zwp_input_method_context_v1 *, const char *text, uint32_t cursor, uint32_t anchor) {
                auto *m = static_cast<Method *>(d);
                m->m_text = text;
                m->m_cursor = cursor;
                m->m_selecting = cursor != anchor;
            },
            [](void *d, zwp_input_method_context_v1 *) { static_cast<Method *>(d)->close(); },
            [](void *d, zwp_input_method_context_v1 *, uint32_t hint, uint32_t purpose) {
                static_cast<Method *>(d)->m_secret = hint & 0xc0 || purpose == 8 || purpose == 13;   // hidden text, sensitive data; password, terminal
            },
            [](void *, zwp_input_method_context_v1 *, uint32_t, uint32_t) {},
            [](void *d, zwp_input_method_context_v1 *, uint32_t serial) { static_cast<Method *>(d)->m_serial = serial; },
            [](void *, zwp_input_method_context_v1 *, const char *) {}};
        zwp_input_method_context_v1_add_listener(c, &l, this);
        m_keyboard = zwp_input_method_context_v1_grab_keyboard(c);
        static const wl_keyboard_listener k{
            [](void *d, wl_keyboard *, uint32_t format, int32_t fd, uint32_t size) { static_cast<Method *>(d)->keymap(format, fd, size); },
            [](void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {},
            [](void *, wl_keyboard *, uint32_t, wl_surface *) {},
            [](void *d, wl_keyboard *, uint32_t serial, uint32_t time, uint32_t key, uint32_t state) { static_cast<Method *>(d)->key(serial, time, key, state); },
            [](void *d, wl_keyboard *, uint32_t serial, uint32_t down, uint32_t latched, uint32_t locked, uint32_t group) {
                auto *m = static_cast<Method *>(d);
                if (m->m_state) xkb_state_update_mask(m->m_state, down, latched, locked, 0, 0, group);
                if (m->m_context) zwp_input_method_context_v1_modifiers(m->m_context, serial, down, latched, locked, group);
            },
            [](void *d, wl_keyboard *, int32_t, int32_t delay) { if (delay > 0) static_cast<Method *>(d)->m_delay = delay; }};
        wl_keyboard_add_listener(m_keyboard, &k, this);
    }

    void deactivate(zwp_input_method_context_v1 *c)
    {
        if (c != m_context) return;
        close();
        m_hold.stop();
        m_held = 0;
        if (m_keyboard) wl_keyboard_destroy(m_keyboard);
        m_keyboard = nullptr;
        zwp_input_method_context_v1_destroy(m_context);
        m_context = nullptr;
    }

    void keymap(uint32_t format, int32_t fd, uint32_t size)
    {
        void *map = format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 ? mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
        if (map != MAP_FAILED) {
            if (m_state) xkb_state_unref(m_state);
            if (m_keymap) xkb_keymap_unref(m_keymap);
            m_keymap = xkb_keymap_new_from_string(m_xkb, static_cast<const char *>(map), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
            m_state = m_keymap ? xkb_state_new(m_keymap) : nullptr;
            munmap(map, size);
        }
        ::close(fd);
    }

    void pass(uint32_t serial, uint32_t time, uint32_t key, uint32_t state) { zwp_input_method_context_v1_key(m_context, serial, time, key, state); }

    void key(uint32_t serial, uint32_t time, uint32_t key, uint32_t state)
    {
        QElapsedTimer took;
        took.start();
        static const int crash = qEnvironmentVariableIntValue("SHELF_IM_CRASH_KEY");
        if (crash && int(key) == crash) abort();
        if (!m_context) return;
        const bool down = state == WL_KEYBOARD_KEY_STATE_PRESSED;
        if (state == 2) {   // "repeated", which KWin sends for apps that leave repeating to it
            if (key != m_swallow) pass(serial, time, key, state);
        } else if (!down) {
            if (key == m_swallow) m_swallow = 0;   // the app was told already, or never saw it go down
            else pass(serial, time, key, state);
            if (key == m_held) {
                m_held = 0;
                m_hold.stop();
            }
        } else if (!(m_popover && popoverKey(key))) {
            close();
            pass(serial, time, key, state);
            m_hold.stop();
            m_held = 0;
            char utf8[8] = {};
            const bool plain = m_state && !xkb_state_mod_name_is_active(m_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE)
                && !xkb_state_mod_name_is_active(m_state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) && !xkb_state_mod_name_is_active(m_state, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE);
            if (plain && !m_secret && xkb_state_key_get_utf8(m_state, key + 8, utf8, sizeof utf8) == 1 && !accentsFor(QLatin1Char(utf8[0])).isEmpty()) {
                m_held = key;
                m_letter = utf8[0];
                m_heldSerial = serial;
                m_heldTime = time;
                m_hold.start(std::clamp(m_delay - 60, 100, kHoldMs));
            }
        }
        wl_display_flush(display);
        static const bool log = qEnvironmentVariableIsSet("SHELF_IM_LOG");
        if (log) std::fprintf(stderr, "key %u %s: %.3f ms\n", key, down ? "down" : state == 2 ? "again" : "up", took.nsecsElapsed() / 1e6);
    }

    void held()
    {
        // the letter must stand before the caret, or it isn't a text that can be changed here
        if (!m_context || !m_held || m_selecting || m_cursor == 0 || m_cursor > m_text.size() || m_text.at(m_cursor - 1) != m_letter) return;
        pass(m_heldSerial, m_heldTime + uint32_t(m_hold.interval()), m_held, WL_KEYBOARD_KEY_STATE_RELEASED);
        m_swallow = m_held;
        QList<PopoverChoice> choices;
        for (const QString &a : accentsFor(QLatin1Char(m_letter))) choices.append({a, QString::number(choices.size() + 1), false});
        QFont font;
        font.setFamily(QString::fromLatin1(shelf::tokens::fontFamilyText));
        m_popover = std::make_unique<ChoicePopover>(ChoicePopover::Row, choices, font, qEnvironmentVariableIsSet("SHELF_IM_DARK"), QColor(0, 122, 255));
        m_surface = wl_compositor_create_surface(compositor);
        m_panelSurface = zwp_input_panel_v1_get_input_panel_surface(panel, m_surface);
        zwp_input_panel_surface_v1_set_overlay_panel(m_panelSurface);
        draw();
    }

    void draw()
    {
        const QSize s = m_popover->wholeSize();
        auto b = std::make_unique<Buffer>();
        b->size = size_t(s.width()) * size_t(s.height()) * 4;
        const int fd = memfd_create("shelf-input-method", MFD_CLOEXEC);
        if (fd < 0 || ftruncate(fd, off_t(b->size)) != 0) return;
        b->data = mmap(nullptr, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (b->data == MAP_FAILED) { b->data = nullptr; ::close(fd); return; }
        wl_shm_pool *pool = wl_shm_create_pool(shm, fd, int(b->size));
        b->buffer = wl_shm_pool_create_buffer(pool, 0, s.width(), s.height(), s.width() * 4, WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        ::close(fd);
        QImage image(static_cast<uchar *>(b->data), s.width(), s.height(), s.width() * 4, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        m_popover->render(&p);
        p.end();
        wl_surface_attach(m_surface, b->buffer, 0, 0);
        wl_surface_damage(m_surface, 0, 0, s.width(), s.height());
        wl_surface_commit(m_surface);
        wl_display_flush(display);
        m_before = std::move(m_buffer);   // KWin may still read it
        m_buffer = std::move(b);
    }

    bool popoverKey(uint32_t key)
    {
        const auto eat = [&] { m_swallow = key; return true; };
        if (key == KEY_ESC) { close(); return eat(); }
        if (key == KEY_LEFT || key == KEY_RIGHT) { m_popover->step(key == KEY_LEFT ? -1 : 1); draw(); return eat(); }
        int i = -1;
        if ((key == KEY_ENTER || key == KEY_SPACE) && m_popover->current() >= 0) i = m_popover->current();
        else if (key >= KEY_1 && key <= KEY_9) i = int(key - KEY_1);
        if (i < 0 || i >= m_popover->count()) return key == KEY_LEFTSHIFT || key == KEY_RIGHTSHIFT;
        const QByteArray with = m_popover->text(i).toUtf8();
        close();
        // not with Backspace: Qt and GTK take the text at once but keys from a queue, so it would delete the accent
        zwp_input_method_context_v1_delete_surrounding_text(m_context, -1, 1);
        zwp_input_method_context_v1_commit_string(m_context, m_serial, with.constData());
        return eat();
    }

    void close()
    {
        if (!m_popover) return;
        if (m_panelSurface) zwp_input_panel_surface_v1_destroy(m_panelSurface);
        if (m_surface) wl_surface_destroy(m_surface);
        m_panelSurface = nullptr;
        m_surface = nullptr;
        m_popover.reset();
    }

    zwp_input_method_context_v1 *m_context = nullptr;
    wl_keyboard *m_keyboard = nullptr;
    xkb_context *m_xkb = nullptr;
    xkb_keymap *m_keymap = nullptr;
    xkb_state *m_state = nullptr;
    QByteArray m_text;
    uint32_t m_cursor = 0, m_serial = 0;
    bool m_secret = false, m_selecting = false;
    uint32_t m_held = 0, m_swallow = 0, m_heldSerial = 0, m_heldTime = 0;
    char m_letter = 0;
    int m_delay = 600;
    QTimer m_hold;
    std::unique_ptr<ChoicePopover> m_popover;
    wl_surface *m_surface = nullptr;
    zwp_input_panel_surface_v1 *m_panelSurface = nullptr;
    std::unique_ptr<Buffer> m_buffer, m_before;
};
}

int main(int argc, char **argv)
{
    wl_display *display = wl_display_connect(nullptr);   // before Qt: WAYLAND_SOCKET counts once
    if (!display) {
        std::fprintf(stderr, "shelf-input-method: no compositor\n");
        return 1;
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");   // Qt only draws the popover
    QGuiApplication app(argc, argv);
    Method m;
    m.display = display;
    static const wl_registry_listener l{
        [](void *d, wl_registry *r, uint32_t name, const char *what, uint32_t) {
            auto *me = static_cast<Method *>(d);
            const auto bind = [&](const wl_interface &i) { return wl_registry_bind(r, name, &i, 1); };
            if (!std::strcmp(what, "wl_compositor")) me->compositor = static_cast<wl_compositor *>(bind(wl_compositor_interface));
            else if (!std::strcmp(what, "wl_shm")) me->shm = static_cast<wl_shm *>(bind(wl_shm_interface));
            else if (!std::strcmp(what, "zwp_input_method_v1")) me->method = static_cast<zwp_input_method_v1 *>(bind(zwp_input_method_v1_interface));
            else if (!std::strcmp(what, "zwp_input_panel_v1")) me->panel = static_cast<zwp_input_panel_v1 *>(bind(zwp_input_panel_v1_interface));
        },
        [](void *, wl_registry *, uint32_t) {}};
    wl_registry_add_listener(wl_display_get_registry(display), &l, &m);
    wl_display_roundtrip(display);
    if (!m.compositor || !m.shm || !m.method || !m.panel) {
        std::fprintf(stderr, "shelf-input-method: KWin only offers this to the input method it starts itself\n");
        return 1;
    }
    m.start();
    QSocketNotifier in(wl_display_get_fd(display), QSocketNotifier::Read);
    QObject::connect(&in, &QSocketNotifier::activated, &app, [&] {
        if (wl_display_dispatch(display) < 0) QCoreApplication::exit(1);
        wl_display_flush(display);
    });
    wl_display_flush(display);
    return app.exec();
}
