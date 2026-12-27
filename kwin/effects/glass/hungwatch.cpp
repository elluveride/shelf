#include "hungwatch.h"

#include "atoms.h"
#include "core/output.h"
#include "cursor.h"
#include "cursorsource.h"
#include "effect/effecthandler.h"
#include "input.h"
#include "pointer_input.h"
#include "utils/cursortheme.h"
#include "wayland/clientconnection.h"
#include "wayland/seat.h"
#include "wayland/surface.h"
#include "wayland/xdgshell.h"
#include "wayland_server.h"
#include "workspace.h"
#include "x11window.h"

#include <xcb/xcbext.h>

#include <algorithm>
#include <cstdlib>

using namespace std::chrono_literals;

namespace KWin
{

static constexpr auto s_interval = 1s;
static constexpr auto s_x11Patience = 2500ms;   // as KWin's for Wayland windows (half of KillPingTimeout)

HungWatch::HungWatch(QObject *parent)
    : QObject(parent)
{
    const auto shells = waylandServer()->findChildren<XdgShellInterface *>();
    for (XdgShellInterface *shell : shells) {
        connect(shell, &XdgShellInterface::toplevelCreated, this, &HungWatch::add);
        connect(shell, &XdgShellInterface::pingDelayed, this, [this](quint32 serial) {
            for (Ping &p : m_clients)
                if (p.serial == serial) {
                    p.hung = true;
                    report();
                }
        });
        connect(shell, &XdgShellInterface::pongReceived, this, [this](quint32 serial) {
            for (Ping &p : m_clients)
                if (p.serial == serial) {
                    p.serial = 0;
                    if (std::exchange(p.hung, false))
                        report();
                }
        });
    }
    connect(workspace(), &Workspace::windowAdded, this, &HungWatch::track);
    connect(workspace(), &Workspace::windowRemoved, this, [this](Window *w) {
        if (const auto *x = qobject_cast<X11Window *>(w))
            m_x11.remove(x->window());
        report();
    });
    for (Window *w : workspace()->windows())
        track(w);
    connect(effects, &EffectsHandler::xcbConnectionChanged, this, [this] {
        ++m_x11Connection;
        m_x11.clear();
        report();
    });
    m_all.setInterval(s_interval);
    connect(&m_all, &QTimer::timeout, this, [this] {
        for (Window *w : workspace()->windows())
            ping(w);
    });
    if (qEnvironmentVariable("SHELF_HUNGWATCH") != u"0")   // tools/dev/hungwatch-cost.py measures KWin without it
        input()->installInputEventSpy(this);
}

HungWatch::~HungWatch() { removeCursor(); }

void HungWatch::add(XdgToplevelInterface *toplevel)
{
    m_toplevels.append(toplevel);
    connect(toplevel, &XdgToplevelInterface::aboutToBeDestroyed, this, [this, toplevel] { m_toplevels.removeOne(toplevel); });
}

void HungWatch::track(Window *w)
{
    connect(w, &Window::unresponsiveChanged, this, &HungWatch::report);
}

bool HungWatch::isHung(const Window *w) const
{
    if (!w || w->isDeleted())
        return false;
    if (w->unresponsive())
        return true;
    if (const auto *x = qobject_cast<const X11Window *>(w))
        return m_x11.value(x->window()).hung;
    return w->surface() && m_clients.value(w->surface()->client()).hung;
}

bool HungWatch::due(const Ping &p) { return !p.serial && Clock::now() - p.sent >= s_interval; }

void HungWatch::ping(Window *w)
{
    if (!w || w->isDeleted())
        return;
    if (auto *x = qobject_cast<X11Window *>(w))
        return pingX11(x);
    if (!w->surface())
        return;
    ClientConnection *client = w->surface()->client();
    if (const auto it = m_clients.constFind(client); it != m_clients.cend() && !due(*it))
        return;
    const auto t = std::find_if(m_toplevels.cbegin(), m_toplevels.cend(), [w](const XdgToplevelInterface *t) { return t->surface() == w->surface(); });
    if (t == m_toplevels.cend())
        return;
    if (!m_clients.contains(client))
        connect(client, &ClientConnection::aboutToBeDestroyed, this, [this, client] { m_clients.remove(client); });
    Ping &p = m_clients[client];
    p.sent = Clock::now();
    p.serial = (*t)->shell()->ping((*t)->xdgSurface());
}

// ---- X11: _NET_WM_PING. Whether the window takes part is asked along with it, and nothing here ever waits: a stuck
// Xwayland answers neither, and then its windows are as dead as the app's own silence would make them.
HungWatch::X11Pongs::X11Pongs(HungWatch *w)
    : X11EventFilter(XCB_CLIENT_MESSAGE)
    , watch(w)
{
}

bool HungWatch::X11Pongs::event(xcb_generic_event_t *event)
{
    const auto *m = reinterpret_cast<xcb_client_message_event_t *>(event);
    if (m->type != atoms->wm_protocols || m->format != 32 || m->data.data32[0] != atoms->net_wm_ping || m->window != effects->x11RootWindow())
        return false;
    const auto it = watch->m_x11.find(m->data.data32[2]);
    if (it != watch->m_x11.end() && it->serial == m->data.data32[1]) {
        it->serial = 0;
        if (std::exchange(it->hung, false))
            watch->report();
    }
    return false;   // KWin's own pings come the same way
}

void HungWatch::pingX11(X11Window *w)
{
    xcb_connection_t *c = effects->xcbConnection();
    if (!c || w->isUnmanaged())
        return;
    const quint32 id = w->window();
    if (!due(m_x11.value(id)))
        return;
    if (!m_x11Pongs)
        m_x11Pongs = std::make_unique<X11Pongs>(this);
    if (!++m_x11Serial)
        ++m_x11Serial;
    m_x11[id] = {m_x11Serial, false, Clock::now()};
    const auto asked = xcb_get_property(c, 0, id, atoms->wm_protocols, XCB_ATOM_ATOM, 0, 64);
    xcb_client_message_event_t m{};
    m.response_type = XCB_CLIENT_MESSAGE;
    m.format = 32;
    m.window = id;
    m.type = atoms->wm_protocols;
    m.data.data32[0] = atoms->net_wm_ping;
    m.data.data32[1] = m_x11Serial;
    m.data.data32[2] = id;
    xcb_send_event(c, 0, id, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&m));
    xcb_flush(c);
    QTimer::singleShot(s_x11Patience, this, [this, id, serial = m_x11Serial, request = asked.sequence, connection = m_x11Connection] {
        checkX11(id, serial, request, connection);
    });
}

void HungWatch::checkX11(quint32 window, quint32 serial, unsigned int request, int connection)
{
    xcb_connection_t *c = effects->xcbConnection();
    if (!c || connection != m_x11Connection)
        return;
    void *answer = nullptr;
    xcb_generic_error_t *error = nullptr;
    const bool arrived = xcb_poll_for_reply(c, request, &answer, &error);
    bool takesPart = false;
    if (auto *r = static_cast<xcb_get_property_reply_t *>(answer); r && r->format == 32) {
        const auto *a = static_cast<const xcb_atom_t *>(xcb_get_property_value(r));
        takesPart = std::find(a, a + r->value_len, xcb_atom_t(atoms->net_wm_ping)) != a + r->value_len;
    }
    std::free(answer);
    std::free(error);
    const auto it = m_x11.find(window);
    const bool open = it != m_x11.end() && it->serial == serial;
    if (!arrived)
        QTimer::singleShot(s_interval, this, [=, this] { checkX11(window, serial, request, connection); });
    if (!open)
        return;
    if (arrived && !takesPart)
        *it = {0, false, it->sent};
    else
        it->hung = true;
    report();
}

// ---- who is told
void HungWatch::report()
{
    QStringList now;
    for (const Window *w : workspace()->windows())
        if (isHung(w))
            now << w->internalId().toString();
    if (now != m_reported) {
        m_reported = now;
        Q_EMIT windowsChanged(now);
    }
    updateCursor();
}

void HungWatch::watchAll(bool on)
{
    if (!on)
        return m_all.stop();
    m_all.start();
    for (Window *w : workspace()->windows())
        ping(w);
}

// over a title bar no window has the pointer's focus: KWin keeps those events
static Window *underPointer()
{
    const PointerInputRedirection *p = input()->pointer();
    return p->decoration() ? p->hover() : p->focus();
}

void HungWatch::pointerMotion(PointerMotionEvent *)
{
    ping(underPointer());
    if ((m_reported.isEmpty() && !m_wait) || m_cursorLater)
        return;
    m_cursorLater = true;   // spies hear of the motion before KWin knows what is under the pointer now
    QMetaObject::invokeMethod(this, [this] { m_cursorLater = false; updateCursor(); }, Qt::QueuedConnection);
}

void HungWatch::pointerButton(PointerButtonEvent *) { ping(underPointer()); }

void HungWatch::keyboardKey(KeyboardKeyEvent *) { ping(workspace()->activeWindow()); }

// ---- the cursor. Set on KWin's Cursor itself: an effect's override cursor would take the clicks away from every window.
void HungWatch::updateCursor()
{
    Cursor *mouse = Cursors::self()->mouse();
    if (!isHung(underPointer()) || waylandServer()->isScreenLocked() || workspace()->moveResizeWindow()
        || waylandServer()->seat()->isDrag())
        return removeCursor();
    if (!m_wait) {
        qreal scale = 1;
        for (const LogicalOutput *o : workspace()->outputs())
            scale = std::max(scale, o->scale());
        m_wait = std::make_unique<ShapeCursorSource>();
        m_wait->setTheme(CursorTheme(mouse->themeName(), mouse->themeSize(), scale));
        m_wait->setShape(QByteArrayLiteral("wait"));
        connect(mouse, &Cursor::cursorChanged, m_wait.get(), [this, mouse] {   // KWin chose another one meanwhile
            if (mouse->source() != m_wait.get()) {
                m_under = mouse->source();
                mouse->setSource(m_wait.get());
            }
        });
    }
    if (mouse->source() != m_wait.get()) {
        m_under = mouse->source();
        mouse->setSource(m_wait.get());
    }
}

void HungWatch::removeCursor()
{
    if (!m_wait)
        return;
    Cursor *mouse = Cursors::self()->mouse();
    const std::unique_ptr<ShapeCursorSource> wait = std::move(m_wait);
    disconnect(mouse, nullptr, wait.get(), nullptr);
    if (mouse->source() == wait.get())
        mouse->setSource(m_under);
}
}
