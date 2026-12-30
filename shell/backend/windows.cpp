#include "windows.h"

#include "docklayout.h"
#include "menukind.h"
#include "musicservice.h"
#include "windoworder.h"
#include "xwaylandguard.h"

#include <QScreen>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <QGuiApplication>
#include <QSet>
#include <QThreadPool>
#include <QTimer>

#include <cerrno>
#include <csignal>
#include <sys/types.h>
#include <qpa/qplatformwindow_p.h>

// QML may construct the singleton itself instead of calling create(), so the first instance registers here and
// C++ callers (global shortcuts) get that one: a second, window-less tracker made Cmd+H a no-op.
static WindowTracker *s_tracker = nullptr;

// ------------------------------------------------------------------ manager global
class WindowTracker::Manager : public QWaylandClientExtensionTemplate<Manager>, public QtWayland::org_kde_plasma_window_management
{
public:
    explicit Manager(WindowTracker *t)
        : QWaylandClientExtensionTemplate<Manager>(16)  // 16: window_with_uuid + resource names; KWin 6.8 offers 21
        , m_tracker(t)
    {
        initialize();
    }
    ~Manager() override
    {
        if (isActive())
            wl_proxy_destroy(reinterpret_cast<wl_proxy *>(object()));
    }

protected:
    void org_kde_plasma_window_management_window_with_uuid(uint32_t, const QString &uuid) override
    {
        auto *w = new PlasmaWindow(m_tracker, uuid, get_window_by_uuid(uuid));
        Q_UNUSED(w) // owned by the tracker once it reports initial_state
    }

private:
    WindowTracker *m_tracker;
};

// ------------------------------------------------------------------ window
PlasmaWindow::PlasmaWindow(WindowTracker *tracker, const QString &id, ::org_kde_plasma_window *object)
    : QObject(tracker), QtWayland::org_kde_plasma_window(object), uuid(id), m_tracker(tracker)
{
}

PlasmaWindow::~PlasmaWindow()
{
    if (isInitialized())
        destroy();
}

void PlasmaWindow::activate()
{
    set_state(ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED,
              ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE);
}

void PlasmaWindow::minimize()
{
    set_state(ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED);
}

void PlasmaWindow::org_kde_plasma_window_title_changed(const QString &t) { title = t; if (ready) m_tracker->windowChanged(this); }
void PlasmaWindow::org_kde_plasma_window_app_id_changed(const QString &a) { appId = a; if (ready) m_tracker->windowChanged(this); }
void PlasmaWindow::org_kde_plasma_window_state_changed(uint32_t f) { state = f; if (ready) m_tracker->windowChanged(this); }
void PlasmaWindow::org_kde_plasma_window_pid_changed(uint32_t p) { pid = p; }
void PlasmaWindow::org_kde_plasma_window_application_menu(const QString &s, const QString &p)
{
    menuService = s;
    menuPath = p;
    if (ready) m_tracker->windowChanged(this);
}
void PlasmaWindow::org_kde_plasma_window_initial_state()
{
    ready = true;
    m_tracker->windowChanged(this);
}
void PlasmaWindow::org_kde_plasma_window_geometry(int32_t x, int32_t y, uint32_t width, uint32_t height)
{
    geometry = QRect(x, y, int(width), int(height));
    m_tracker->windowMoved(this);
}
void PlasmaWindow::org_kde_plasma_window_unmapped()
{
    m_tracker->windowGone(this);
}

// ------------------------------------------------------------------ tracker
WindowTracker::WindowTracker(QObject *parent)
    : QAbstractListModel(parent)
{
    if (!s_tracker)
        s_tracker = this;
    if (QGuiApplication::platformName().startsWith(u"wayland")) {
        m_manager = new Manager(this);
        connect(m_manager, &Manager::activeChanged, this, &WindowTracker::availableChanged);
        QDBusConnection::sessionBus().connect(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"), QStringLiteral("org.shelf.Glass"),
                                              QStringLiteral("HungWindowsChanged"), this, SLOT(onHungWindows(QStringList)));
    }
}

WindowTracker::~WindowTracker()
{
    if (s_tracker == this)
        s_tracker = nullptr;
    qDeleteAll(m_windows);
    delete m_manager;
}

WindowTracker *WindowTracker::create(QQmlEngine *, QJSEngine *)
{
    if (!s_tracker)
        new WindowTracker(nullptr);   // registers itself
    QJSEngine::setObjectOwnership(s_tracker, QJSEngine::CppOwnership);
    return s_tracker;
}

WindowTracker *WindowTracker::instance() { return s_tracker; }

QVariantMap WindowTracker::frontWindow() const
{
    if (!m_active || m_desktopFocused || m_active->isMinimized())
        return {};
    return {{QStringLiteral("uuid"), m_active->uuid}, {QStringLiteral("appId"), m_active->appId}, {QStringLiteral("title"), m_active->title}, {QStringLiteral("pid"), int(m_active->pid)}};
}

bool WindowTracker::available() const { return m_manager && m_manager->isActive(); }

void WindowTracker::windowChanged(PlasmaWindow *w)
{
    // a hidden window that came back by any path (KWin activation, xdg-activation, a script) is no longer hidden
    const bool was = w->lastMinimized;
    w->lastMinimized = w->isMinimized();
    if (was && !w->lastMinimized) {
        m_hidden.remove(w->uuid);
        if (m_closed.remove(w->uuid))
            Q_EMIT closedChanged();
    }
    const qsizetype i = m_windows.indexOf(w);
    if (i < 0) {
        if (w->skipTaskbar())
            return; // panels, OSDs, our own helpers
        if (w->isMinimized() && w->skipSwitcher()) {   // closed before this shell started (closeWindowOnly)
            m_hidden.insert(w->uuid);
            m_closed.insert(w->uuid);
            Q_EMIT closedChanged();
        }
        beginInsertRows({}, int(m_windows.size()), int(m_windows.size()));
        m_windows.append(w);
        endInsertRows();
    } else {
        Q_EMIT dataChanged(index(int(i)), index(int(i)));
    }
    recompute();
}

void WindowTracker::windowGone(PlasmaWindow *w)
{
    if (const qsizetype i = m_windows.indexOf(w); i >= 0) {
        beginRemoveRows({}, int(i), int(i));
        m_windows.removeAt(i);
        endRemoveRows();
    }
    if (m_minimizedOrder.removeAll(w->uuid))
        Q_EMIT minimizedChanged();
    m_windowMru.removeAll(w->uuid);
    m_hidden.remove(w->uuid);
    if (m_closed.remove(w->uuid))
        Q_EMIT closedChanged();
    if (m_active == w) {
        // The front app quit: the menu bar falls back to Finder (it kept showing the closed app's name before)
        m_active = nullptr;
        Q_EMIT activeChanged();
    }
    w->deleteLater();
    recompute();
}

// Agent processes whose windows never become "the app" (macOS LSUIElement agents such as SecurityAgent, which draws
// the authentication prompt): while one is focused the menu bar keeps the app that asked, and they get no Dock tile
// or Cmd+Tab entry. The menu bar used to read "Polkitagent" while the password prompt was up.
bool WindowTracker::isAgentApp(const QString &appId)
{
    return appId == u"org.shelf.polkitagent" || appId == u"shelf-polkit-agent"
        || appId == u"org.shelf.notresponding"   // KWin's "not responding" alert
        || appId == u"org.shelf.netagent" || appId == u"shelf-net-agent"   // Wi-Fi / Bluetooth / server alerts
        || appId == u"org.shelf.shell" || appId == u"shelf-shell"      // the About panel belongs to the app it is about
        || appId == u"org.shelf.quicklook";   // Quick Look belongs to the app it was opened from (Finder)
}

void WindowTracker::recompute()
{
    PlasmaWindow *active = nullptr;
    QStringList running;
    for (PlasmaWindow *w : std::as_const(m_windows)) {
        if (isAgentApp(w->appId))
            continue;
        if (w->isActive())
            active = w;
        if (!w->appId.isEmpty() && !running.contains(w->appId))
            running << w->appId;
    }
    // Focus moving to a shell layer surface (Spotlight, menus) reports no active toplevel: keep the last app,
    // like macOS keeps the frontmost app while a menu is open.
    if (active && !active->appId.isEmpty()) {
        m_mru.removeAll(active->appId);
        m_mru.prepend(active->appId);
    }
    if (active && (m_windowMru.isEmpty() || m_windowMru.first() != active->uuid))
        m_windowMru = WindowOrder::touch(m_windowMru, active->uuid);

    // a window getting activated (KWin reports a new active toplevel) ends desktop focus
    if (active != m_seenActive) {
        m_seenActive = active;
        if (active && m_desktopFocused) {
            m_desktopFocused = false;
            Q_EMIT activeChanged();
        }
    }
    if (active && active != m_active) {
        m_active = active;
        Q_EMIT activeChanged();
    } else if (active && active == m_active) {
        Q_EMIT activeChanged(); // title / menu may have changed
    }
    QStringList minimized;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->isMinimized() && !m_hidden.contains(w->uuid))
            minimized << w->uuid;
    const QStringList order = DockLayout::minimizedOrder(m_minimizedOrder, minimized);
    if (order != m_minimizedOrder) {
        m_minimizedOrder = order;
        Q_EMIT minimizedChanged();
    }
    QStringList attention;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->demandsAttention() && !w->isActive() && !w->appId.isEmpty() && !attention.contains(w->appId))
            attention << w->appId;
    if (attention != m_attention) {
        m_attention = attention;
        Q_EMIT attentionChanged();
    }
    const QStringList mruBefore = m_mruEmitted;
    if (running != m_running || appsByRecency() != mruBefore) {
        m_running = running;
        m_mruEmitted = appsByRecency();
        Q_EMIT runningChanged();
    }
    Q_EMIT arrangementChanged();
}

QString WindowTracker::activeAppId() const { return m_active && !m_desktopFocused ? m_active->appId : QString(); }
QString WindowTracker::activeTitle() const { return m_active && !m_desktopFocused ? m_active->title : QString(); }
QString WindowTracker::activeMenuService() const { return m_active && !m_desktopFocused ? m_active->menuService : QString(); }
QString WindowTracker::activeMenuPath() const { return m_active && !m_desktopFocused ? m_active->menuPath : QString(); }
QString WindowTracker::activeMenuKind() const
{
    if (!m_active || m_desktopFocused)
        return {};
    if (MusicService::isSpotifyWindow(m_active->appId))   // Music or an app like others: that can change while it runs
        return MenuKind::forWindow(m_active->appId, m_active->pid);
    if (m_active->menuKindFor != m_active->appId) {
        m_active->menuKind = MenuKind::forWindow(m_active->appId, m_active->pid);
        if (m_active->pid > 1)   // the pid event can follow the app id
            m_active->menuKindFor = m_active->appId;
    }
    return m_active->menuKind;
}

void WindowTracker::focusDesktop()
{
    // The desktop surface takes keyboard focus on click (on-demand), so KWin deactivates the window; the next
    // activation (click on a window, Cmd+Tab, Dock) reports a new active toplevel and recompute() clears this.
    if (m_desktopFocused)
        return;
    m_desktopFocused = true;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->isActive())
            m_seenActive = w;   // still active until KWin's update arrives; only a later activation counts
    Q_EMIT activeChanged();
}
QStringList WindowTracker::runningAppIds() const { return m_running; }

QStringList WindowTracker::appsByRecency() const
{
    QStringList out;
    for (const QString &a : m_mru)
        if (m_running.contains(a))
            out << a;
    for (const QString &a : m_running)  // never-activated apps go last, in mapping order
        if (!out.contains(a))
            out << a;
    return out;
}

void WindowTracker::closeApp(const QString &appId)
{
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId)
            w->close();
}

bool WindowTracker::activateWindow(const QString &uuid)
{
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->uuid == uuid) {
            if (m_hidden.contains(uuid)) {   // a hidden app comes back whole, this window in front
                QStringList hidden;
                for (PlasmaWindow *o : std::as_const(m_windows))
                    if (o->appId == w->appId && o != w && m_hidden.contains(o->uuid) && !m_closed.contains(o->uuid))
                        hidden << o->uuid;
                unhide(WindowOrder::unhideOrder(m_windowMru, hidden) << uuid);
                return true;
            }
            w->activate();
            return true;
        }
    return false;
}

bool WindowTracker::activateApp(const QString &appId)
{
    QList<PlasmaWindow *> mine;
    QStringList hidden;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId) {
            mine << w;
            if (m_hidden.contains(w->uuid))
                hidden << w->uuid;
        }
    if (mine.isEmpty())
        return false;
    if (!hidden.isEmpty()) {
        // unhide only: activating them through KWin too would race the instant unminimize and play the Genie
        unhide(WindowOrder::unhideOrder(m_windowMru, hidden));
        return true;
    }
    // Raising every window in creation order (and unminimizing all of them) reshuffled the app's stacking and
    // focused a window you hadn't used last: keep their order, last used in front.
    QStringList shown, minimized;
    QHash<QString, PlasmaWindow *> byUuid;
    for (PlasmaWindow *w : std::as_const(mine)) {
        byUuid.insert(w->uuid, w);
        (w->isMinimized() ? minimized : shown) << w->uuid;
    }
    for (const QString &uuid : WindowOrder::raiseOrder(m_windowMru, shown, minimized))
        byUuid.value(uuid)->activate();
    return true;
}

void WindowTracker::minimizeActive()
{
    if (m_active)
        m_active->minimize();
}

void WindowTracker::minimizeApp(const QString &appId)
{
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId && !w->isMinimized())
            w->minimize();
}

void WindowTracker::closeActive()
{
    if (m_active)
        m_active->close();
}

void WindowTracker::closeAllOfActive()
{
    if (m_active && !m_desktopFocused && !m_active->appId.isEmpty())
        closeApp(m_active->appId);
}

void WindowTracker::minimizeAllOfActive()
{
    if (m_active && !m_desktopFocused && !m_active->appId.isEmpty())
        minimizeApp(m_active->appId);
}

void WindowTracker::toggleActiveState(const QString &which)
{
    if (!m_active)
        return;
    const quint32 flag = which == u"fullscreen" ? ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN
                       : which == u"maximized"  ? ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZED : 0;
    if (flag)
        m_active->set_state(flag, (m_active->state & flag) ? 0 : flag);
}

void WindowTracker::refocusActive()
{
    if (m_active && !m_desktopFocused)
        m_active->activate();
}

void WindowTracker::forceQuitApp(const QString &appId)
{
    QSet<quint32> pids;
    QHash<QString, quint32> killed;   // window -> its process
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId && w->pid > 1 && qint64(w->pid) != QCoreApplication::applicationPid()) {
            pids.insert(w->pid);
            killed.insert(w->uuid, w->pid);
        }
    for (quint32 pid : std::as_const(pids))
        ::kill(pid_t(pid), SIGKILL);
    // A window that outlives its process is an X11 app's, and Xwayland hasn't noticed: it may be stuck
    QTimer::singleShot(2000, this, [this, killed] {
        for (PlasmaWindow *w : std::as_const(m_windows))
            if (killed.contains(w->uuid) && ::kill(pid_t(killed.value(w->uuid)), 0) != 0 && errno == ESRCH) {
                QThreadPool::globalInstance()->start([] { ShelfKit::Xwayland::endIfStuck(); });
                return;
            }
    });
}

static QDBusMessage glassCall(const QString &method, const QStringList &uuids)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                                    QStringLiteral("org.shelf.Glass"), method);
    m << uuids;
    return m;
}

QStringList WindowTracker::hungAppIds() const
{
    QStringList out;
    for (const PlasmaWindow *w : m_windows)
        if (m_hung.contains(w->uuid) && !out.contains(w->appId))
            out << w->appId;
    return out;
}

void WindowTracker::onHungWindows(const QStringList &uuids)
{
    if (uuids == m_hung)
        return;
    m_hung = uuids;
    Q_EMIT hungChanged();
}

void WindowTracker::watchHung(bool on)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                                    QStringLiteral("org.shelf.Glass"), QStringLiteral("WatchHung"));
    m << on;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().asyncCall(m);
    if (!on)
        return;
    QDBusMessage get = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    get << QStringLiteral("org.shelf.Glass") << QStringLiteral("HungWindows");
    get.setAutoStartService(false);
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, 2000), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, watch] {
        watch->deleteLater();
        if (const QDBusPendingReply<QDBusVariant> r = *watch; r.isValid())
            onHungWindows(r.value().variant().toStringList());
    });
}

void WindowTracker::hideApp(const QString &appId)
{
    if (appId.isEmpty())
        return;
    QStringList uuids;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId && !w->isMinimized()) {
            uuids << w->uuid;
            m_hidden.insert(w->uuid);
        }
    if (!uuids.isEmpty())
        putAway(uuids, QStringLiteral("HideWindows"));
}

bool WindowTracker::closeWindowOnly(const QString &uuid)
{
    for (PlasmaWindow *w : std::as_const(m_windows)) {
        if (w->uuid != uuid)
            continue;
        if (w->state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN)   // its Space goes with it
            w->set_state(ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN, 0);
        m_hidden.insert(uuid);
        m_closed.insert(uuid);
        Q_EMIT closedChanged();
        putAway({uuid}, QStringLiteral("CloseWindows"));
        return true;
    }
    return false;
}

void WindowTracker::putAway(const QStringList &uuids, const QString &method)
{
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(glassCall(method, uuids)), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, uuids](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (!c->isError())
            return;
        for (PlasmaWindow *w : std::as_const(m_windows))   // no shelf-glass (or an old one): plain minimize
            if (uuids.contains(w->uuid))
                w->minimize();
    });
    recompute();
}

void WindowTracker::hideOthers(const QString &keepAppId)
{
    const QString keep = keepAppId.isEmpty() && m_active ? m_active->appId : keepAppId;
    for (const QString &a : std::as_const(m_running))
        if (a != keep)
            hideApp(a);
}

void WindowTracker::showAll()
{
    QStringList hidden;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (m_hidden.contains(w->uuid) && !m_closed.contains(w->uuid))
            hidden << w->uuid;
    if (hidden.isEmpty())
        return;
    QStringList order = WindowOrder::unhideOrder(m_windowMru, hidden);
    if (m_active && !m_hidden.contains(m_active->uuid))
        order << m_active->uuid;   // UnhideWindows activates the last one: keep the front window in front
    unhide(order);
}

bool WindowTracker::isAppHidden(const QString &appId) const
{
    for (PlasmaWindow *w : m_windows)
        if (w->appId == appId && m_hidden.contains(w->uuid) && !m_closed.contains(w->uuid))
            return true;
    return false;
}

void WindowTracker::unhide(const QStringList &uuids)
{
    bool opened = false;
    for (const QString &u : uuids) {
        m_hidden.remove(u);
        opened = m_closed.remove(u) || opened;
    }
    if (opened)
        Q_EMIT closedChanged();
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(glassCall(QStringLiteral("UnhideWindows"), uuids)), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, uuids](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (!c->isError())
            return;
        for (const QString &u : uuids)   // fallback: KWin activation (unminimizes with its effect)
            for (PlasmaWindow *w : std::as_const(m_windows))
                if (w->uuid == u)
                    w->activate();
    });
    recompute();
}

bool WindowTracker::cycleAppWindows(bool reverse)
{
    if (!m_active || m_active->appId.isEmpty())
        return false;
    QStringList candidates;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == m_active->appId && !w->isMinimized())
            candidates << w->uuid;
    const WindowOrder::Cycle c = WindowOrder::cycle(WindowOrder::touch(m_windowMru, m_active->uuid), candidates, reverse);
    if (c.target.isEmpty())
        return false;
    m_windowMru = c.mru;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->uuid == c.target)
            w->activate();
    return true;
}

QVariantList WindowTracker::windowsOf(const QString &appId) const
{
    QVariantList out;
    for (PlasmaWindow *w : m_windows)
        if (w->appId == appId)
            out << QVariantMap{{QStringLiteral("uuid"), w->uuid}, {QStringLiteral("title"), w->title},
                               {QStringLiteral("minimized"), w->isMinimized()}, {QStringLiteral("closed"), m_closed.contains(w->uuid)}};
    return out;
}

QVariantList WindowTracker::minimizedWindows() const
{
    QVariantList out;
    for (const QString &u : m_minimizedOrder)
        for (PlasmaWindow *w : m_windows)
            if (w->uuid == u)
                out << QVariantMap{{QStringLiteral("uuid"), w->uuid}, {QStringLiteral("appId"), w->appId},
                                   {QStringLiteral("title"), w->title}};
    return out;
}

QVariantList WindowTracker::allWindows() const
{
    QVariantList out;
    for (PlasmaWindow *w : m_windows)
        out << QVariantMap{{QStringLiteral("uuid"), w->uuid}, {QStringLiteral("appId"), w->appId},
                           {QStringLiteral("title"), w->title}, {QStringLiteral("minimized"), w->isMinimized()},
                           {QStringLiteral("screen"), w->screen}};
    return out;
}

bool WindowTracker::isCovered(const QString &uuid) const
{
    QHash<QString, WindowOrder::Place> shown;
    for (const PlasmaWindow *w : m_windows)
        if (!w->isMinimized())
            shown.insert(w->uuid, {w->geometry, w->desktops});
    return WindowOrder::covered(m_windowMru, shown, uuid);
}

void WindowTracker::windowMoved(PlasmaWindow *w)
{
    Q_EMIT arrangementChanged();
    QString best;
    qint64 most = 0;
    const auto screens = QGuiApplication::screens();
    for (const QScreen *s : screens) {
        const QRect r = s->geometry() & w->geometry;
        if (const qint64 area = r.isEmpty() ? 0 : qint64(r.width()) * r.height(); area > most) {
            most = area;
            best = s->name();
        }
    }
    if (best.isEmpty() || best == w->screen)
        return;
    w->screen = best;
    Q_EMIT windowScreensChanged();
}

bool WindowTracker::windowUnder(const QRectF &rect) const
{
    return std::any_of(m_windows.cbegin(), m_windows.cend(), [&](const PlasmaWindow *w) {
        return !w->isMinimized() && rect.intersects(w->geometry)
            && (!m_active || w->desktops.isEmpty() || m_active->desktops.isEmpty() || w->desktops.intersects(m_active->desktops));
    });
}

void WindowTracker::setMinimizedGeometry(const QString &uuid, QWindow *panel, const QRectF &rect)
{
    if (!panel)
        return;
    auto *wl = panel->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    ::wl_surface *surface = wl ? wl->surface() : nullptr;
    if (!surface)
        return;
    const QRect r = rect.toAlignedRect();
    for (PlasmaWindow *w : std::as_const(m_windows)) {
        if (w->uuid != uuid)
            continue;
        if (w->minimizedGeometry == r && w->minimizedSurface == surface)
            return;
        if (w->minimizedPanel && w->minimizedPanel != panel) {   // the window changed screens: the other Dock lets go
            auto *old = w->minimizedPanel->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
            if (::wl_surface *s = old ? old->surface() : nullptr)
                w->unset_minimized_geometry(s);
        }
        w->minimizedPanel = panel;
        w->minimizedGeometry = r;
        w->minimizedSurface = surface;
        if (r.isEmpty())
            w->unset_minimized_geometry(surface);
        else
            w->set_minimized_geometry(surface, r.x(), r.y(), r.width(), r.height());
        return;
    }
}

int WindowTracker::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_windows.size()); }

QVariant WindowTracker::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_windows.size())
        return {};
    const PlasmaWindow *w = m_windows[index.row()];
    switch (role) {
    case UuidRole: return w->uuid;
    case Qt::DisplayRole:
    case TitleRole: return w->title;
    case AppIdRole: return w->appId;
    case ActiveRole: return w->isActive();
    case MinimizedRole: return w->isMinimized();
    case PidRole: return w->pid;
    }
    return {};
}

QHash<int, QByteArray> WindowTracker::roleNames() const
{
    return {{UuidRole, "uuid"}, {TitleRole, "title"}, {AppIdRole, "appId"}, {ActiveRole, "active"},
            {MinimizedRole, "minimized"}, {PidRole, "pid"}};
}
