#include "windows.h"

#include "docklayout.h"

#include <QGuiApplication>
#include <qpa/qplatformwindow_p.h>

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
void PlasmaWindow::org_kde_plasma_window_unmapped()
{
    m_tracker->windowGone(this);
}

// ------------------------------------------------------------------ tracker
WindowTracker::WindowTracker(QObject *parent)
    : QAbstractListModel(parent)
{
    if (QGuiApplication::platformName().startsWith(u"wayland")) {
        m_manager = new Manager(this);
        connect(m_manager, &Manager::activeChanged, this, &WindowTracker::availableChanged);
    }
}

WindowTracker::~WindowTracker()
{
    qDeleteAll(m_windows);
    delete m_manager;
}

WindowTracker *WindowTracker::create(QQmlEngine *, QJSEngine *)
{
    static WindowTracker *instance = new WindowTracker;
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

bool WindowTracker::available() const { return m_manager && m_manager->isActive(); }

void WindowTracker::windowChanged(PlasmaWindow *w)
{
    const qsizetype i = m_windows.indexOf(w);
    if (i < 0) {
        if (w->skipTaskbar())
            return; // panels, OSDs, our own helpers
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
    if (m_active == w) {
        // The front app quit: the menu bar falls back to Finder (it kept showing the closed app's name before)
        m_active = nullptr;
        Q_EMIT activeChanged();
    }
    w->deleteLater();
    recompute();
}

void WindowTracker::recompute()
{
    PlasmaWindow *active = nullptr;
    QStringList running;
    for (PlasmaWindow *w : std::as_const(m_windows)) {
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
        if (w->isMinimized())
            minimized << w->uuid;
    const QStringList order = DockLayout::minimizedOrder(m_minimizedOrder, minimized);
    if (order != m_minimizedOrder) {
        m_minimizedOrder = order;
        Q_EMIT minimizedChanged();
    }
    const QStringList mruBefore = m_mruEmitted;
    if (running != m_running || appsByRecency() != mruBefore) {
        m_running = running;
        m_mruEmitted = appsByRecency();
        Q_EMIT runningChanged();
    }
}

QString WindowTracker::activeAppId() const { return m_active && !m_desktopFocused ? m_active->appId : QString(); }
QString WindowTracker::activeTitle() const { return m_active && !m_desktopFocused ? m_active->title : QString(); }
QString WindowTracker::activeMenuService() const { return m_active && !m_desktopFocused ? m_active->menuService : QString(); }
QString WindowTracker::activeMenuPath() const { return m_active && !m_desktopFocused ? m_active->menuPath : QString(); }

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
            w->activate();
            return true;
        }
    return false;
}

bool WindowTracker::activateApp(const QString &appId)
{
    QList<PlasmaWindow *> mine;
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId)
            mine << w;
    if (mine.isEmpty())
        return false;
    // raise the others first, then the most recently created one so it is frontmost
    for (PlasmaWindow *w : std::as_const(mine))
        w->activate();
    mine.last()->activate();
    return true;
}

void WindowTracker::minimizeActive()
{
    if (m_active)
        m_active->minimize();
}

void WindowTracker::closeActive()
{
    if (m_active)
        m_active->close();
}

void WindowTracker::hideApp(const QString &appId)
{
    for (PlasmaWindow *w : std::as_const(m_windows))
        if (w->appId == appId)
            w->minimize();
}

QVariantList WindowTracker::windowsOf(const QString &appId) const
{
    QVariantList out;
    for (PlasmaWindow *w : m_windows)
        if (w->appId == appId)
            out << QVariantMap{{QStringLiteral("uuid"), w->uuid}, {QStringLiteral("title"), w->title},
                               {QStringLiteral("minimized"), w->isMinimized()}};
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
                           {QStringLiteral("title"), w->title}, {QStringLiteral("minimized"), w->isMinimized()}};
    return out;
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
