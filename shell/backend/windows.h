#pragma once
#include <QPointer>
#include <QAbstractListModel>
#include <QQmlEngine>
#include <QRect>
#include <QSet>
#include <QWindow>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-plasma-window-management.h"

class PlasmaWindow;

// Toplevel windows from KWin's org_kde_plasma_window_management (IDEA.md 5.1, 5.2): drives the active-app name,
// the Dock's running dots / activate-on-click, and the global menu address (application_menu event).
class WindowTracker : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // The desktop (wallpaper / widgets) was clicked and no window has been activated since: macOS's "Finder is
    // frontmost with no window", so the menu bar says Finder and desktop widgets show in full colour.
    Q_PROPERTY(bool desktopFocused READ desktopFocused NOTIFY activeChanged)
    Q_PROPERTY(QString activeAppId READ activeAppId NOTIFY activeChanged)
    Q_PROPERTY(QString activeTitle READ activeTitle NOTIFY activeChanged)
    Q_PROPERTY(QString activeMenuService READ activeMenuService NOTIFY activeChanged)
    Q_PROPERTY(QString activeMenuPath READ activeMenuPath NOTIFY activeChanged)
    // fallback menu set for the front app: "firefox", "chromium", "electron", "music" or "" (MenuKind)
    Q_PROPERTY(QString activeMenuKind READ activeMenuKind NOTIFY activeChanged)
    Q_PROPERTY(QStringList runningAppIds READ runningAppIds NOTIFY runningChanged)
    // Running apps, most recently active first (Cmd+Tab order, IDEA.md 5.3)
    Q_PROPERTY(QStringList appsByRecency READ appsByRecency NOTIFY runningChanged)
    // Minimized windows in the order they were minimized ({uuid, appId, title}): the Dock's window tiles (5.2)
    Q_PROPERTY(QVariantList minimizedWindows READ minimizedWindows NOTIFY minimizedChanged)
    // Apps with a window asking for attention (KWin demands-attention, e.g. xdg-activation without focus): the Dock
    // bounces their icon (macOS NSApplication requestUserAttention)
    // Windows that were closed while their app goes on (closeWindowOnly), by uuid
    Q_PROPERTY(QStringList closedWindows READ closedWindows NOTIFY closedChanged)
    Q_PROPERTY(QStringList attentionAppIds READ attentionAppIds NOTIFY attentionChanged)
    // Apps that don't answer (shelf-glass, kwin/effects/glass/hungwatch.h): those in use are noticed by themselves, the
    // others while watchHung is on (the Force Quit window)
    Q_PROPERTY(QStringList hungAppIds READ hungAppIds NOTIFY hungChanged)

public:
    enum Role { UuidRole = Qt::UserRole + 1, TitleRole, AppIdRole, ActiveRole, MinimizedRole, PidRole };
    explicit WindowTracker(QObject *parent);
    ~WindowTracker() override;
    static WindowTracker *create(QQmlEngine *, QJSEngine *);
    static WindowTracker *instance();   // nullptr until QML has made it

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool available() const;
    QString activeAppId() const;
    bool desktopFocused() const { return m_desktopFocused; }
    Q_INVOKABLE void focusDesktop();
    QString activeTitle() const;
    // {uuid, appId, title, pid} of the window the user is looking at; {} when it is the desktop or a minimized window
    QVariantMap frontWindow() const;
    Q_INVOKABLE QString frontWindowId() const { return frontWindow().value(QStringLiteral("uuid")).toString(); }
    QString activeMenuService() const;
    QString activeMenuPath() const;
    QString activeMenuKind() const;
    QStringList runningAppIds() const;
    QStringList attentionAppIds() const { return m_attention; }
    QStringList appsByRecency() const;
    QStringList hungAppIds() const;
    Q_INVOKABLE void watchHung(bool on);
    Q_INVOKABLE void closeApp(const QString &appId);   // Cmd+Q from the switcher: close every window

    // Bring the app's on-screen windows forward, last used in front (WindowOrder::raiseOrder); minimized ones only
    // when nothing else is on screen.
    Q_INVOKABLE bool activateApp(const QString &appId);
    Q_INVOKABLE bool activateWindow(const QString &uuid);
    Q_INVOKABLE void minimizeActive();
    void minimizeApp(const QString &appId);   // every window (Opt+Cmd+M)
    Q_INVOKABLE void closeActive();
    // Opt+Cmd+W and Opt+Cmd+M, File > Close All and Window > Minimize All: every window of the front app, minimized ones
    // included when closing. Each window is asked to close, so each still asks about its own unsaved work.
    Q_INVOKABLE void closeAllOfActive();
    Q_INVOKABLE void minimizeAllOfActive();
    // Force Quit (Opt+Cmd+Esc): SIGKILL every process owning one of the app's windows (never the shell itself)
    Q_INVOKABLE void forceQuitApp(const QString &appId);
    // Window menu > Zoom ("maximized") and View > Enter Full Screen ("fullscreen") for the front window
    Q_INVOKABLE void toggleActiveState(const QString &which);
    // Give the keyboard back to the front window after a shell surface (an open menu) took it: KWin leaves no
    // window active when an exclusive-keyboard layer surface unmaps, so fallback menu keys went nowhere.
    Q_INVOKABLE void refocusActive();
    // Hide (Cmd+H, IDEA.md 5.3): the app's windows go away at once (no Genie) and come back together, also without
    // animation, when the app is activated again (Dock, Cmd+Tab, Spotlight). shelf-glass does the instant
    // minimize/unminimize (org.shelf.Glass.HideWindows); without it they are minimized normally. Hidden windows are
    // not "minimized" for the Dock's window tiles.
    Q_INVOKABLE void hideApp(const QString &appId);
    Q_INVOKABLE void hideOthers(const QString &keepAppId = QString());   // Opt+Cmd+H (default: keep the active app)
    Q_INVOKABLE bool isAppHidden(const QString &appId) const;
    Q_INVOKABLE void showAll();   // app menu > Show All: every hidden app comes back, the front app stays in front
    // The window goes, its app stays (Music plays on): as on a Mac there is no tile then, only the app's dot. For KWin it is
    // minimized (org.shelf.Glass.CloseWindows), so it keeps its place and size, plays on, is closed at logout like every
    // other, and whatever brings a window back brings this one: the Dock, Cmd+Tab, Spotlight. Without the shell or
    // shelf-glass it is an ordinary minimized window, never an app that nobody can reach. False: no such window.
    Q_INVOKABLE bool closeWindowOnly(const QString &uuid);
    Q_INVOKABLE bool isClosed(const QString &uuid) const { return m_closed.contains(uuid); }
    QStringList closedWindows() const { return m_closed.values(); }
    // Cmd+` / Cmd+Shift+`: the active app's next / previous window (every window in turn, like macOS)
    Q_INVOKABLE bool cycleAppWindows(bool reverse = false);
    Q_INVOKABLE QVariantList windowsOf(const QString &appId) const;
    QVariantList minimizedWindows() const;
    // an app window under this rect (global coordinates) in the front app's Space? Text without glass asks before it opens.
    Q_INVOKABLE bool windowUnder(const QRectF &rect) const;
    // nobody can see it: one other window lies over all of it (WindowOrder::covered). arrangementChanged: ask again.
    Q_INVOKABLE bool isCovered(const QString &uuid) const;
    // Every window (minimized or not) of every app: {uuid, appId, title, minimized, screen}; screen = the output most
    // of it is on ("" until KWin has said where it is)
    Q_INVOKABLE QVariantList allWindows() const;
    // Where the window minimizes to (KWin's Magic Lamp / Scale target): `rect` in `panel`'s surface coordinates.
    // Sent only when it changed. An empty rect unsets it. One panel per window: KWin would pick between several by the
    // distance of their top-left corners, i.e. often the wrong screen's Dock.
    Q_INVOKABLE void setMinimizedGeometry(const QString &uuid, QWindow *panel, const QRectF &rect);

    // called by PlasmaWindow
    void windowChanged(PlasmaWindow *w);
    void windowGone(PlasmaWindow *w);
    void windowMoved(PlasmaWindow *w);
    void desktopsChanged() { Q_EMIT arrangementChanged(); }

Q_SIGNALS:
    void availableChanged();
    void activeChanged();
    void runningChanged();
    void minimizedChanged();
    void windowScreensChanged();   // a window is on another screen now
    void arrangementChanged();     // a window moved, came, went or got the focus; often
    void attentionChanged();
    void hungChanged();
    void closedChanged();

private Q_SLOTS:
    void onHungWindows(const QStringList &uuids);

private:
    class Manager;
    Manager *m_manager = nullptr;
    QList<PlasmaWindow *> m_windows;
    PlasmaWindow *m_active = nullptr;
    QStringList m_running;
    QStringList m_attention;
    QStringList m_hung;             // windows, uuids
    QStringList m_mru;
    bool m_desktopFocused = false;
    void *m_seenActive = nullptr;   // the toplevel KWin last reported active (nullptr = none)
    QStringList m_mruEmitted;
    QStringList m_minimizedOrder;   // uuids, see DockLayout::minimizedOrder
    QStringList m_windowMru;        // window uuids, most recently active first (WindowOrder)
    QSet<QString> m_hidden;         // uuids minimized by Hide, and those of m_closed
    QSet<QString> m_closed;
    void putAway(const QStringList &uuids, const QString &method);
    void recompute();
public:
    static bool isAgentApp(const QString &appId);   // polkit prompt, Quick Look etc.: no Dock tile, never the menu bar's app (recompute)
private:
    void unhide(const QStringList &uuids);   // brings them back (last = front) and activates the last
};

class PlasmaWindow : public QObject, public QtWayland::org_kde_plasma_window
{
    Q_OBJECT
public:
    PlasmaWindow(WindowTracker *tracker, const QString &uuid, ::org_kde_plasma_window *object);
    ~PlasmaWindow() override;

    QString uuid, title, appId, menuService, menuPath;
    mutable QString menuKind, menuKindFor;   // cached MenuKind, and the app id it was read for
    quint32 state = 0;
    quint32 pid = 0;
    bool ready = false;
    bool lastMinimized = false;   // state at the last windowChanged (WindowTracker's hidden bookkeeping)
    bool isActive() const { return state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE; }
    bool isMinimized() const { return state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED; }
    bool demandsAttention() const { return state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_DEMANDS_ATTENTION; }
    bool skipSwitcher() const { return state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPSWITCHER; }
    bool skipTaskbar() const { return state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPTASKBAR; }
    void activate();
    void minimize();
    QRect minimizedGeometry;   // last one sent
    void *minimizedSurface = nullptr;   // the panel's wl_surface it was sent for (re-sent after a remap)
    QPointer<QWindow> minimizedPanel;
    QRect geometry;                     // frame, global logical coordinates
    QString screen;
    QSet<QString> desktops;             // virtual desktops it is on, none = all

protected:
    void org_kde_plasma_window_title_changed(const QString &title) override;
    void org_kde_plasma_window_app_id_changed(const QString &app_id) override;
    void org_kde_plasma_window_state_changed(uint32_t flags) override;
    void org_kde_plasma_window_pid_changed(uint32_t pid) override;
    void org_kde_plasma_window_application_menu(const QString &service_name, const QString &object_path) override;
    void org_kde_plasma_window_initial_state() override;
    void org_kde_plasma_window_unmapped() override;
    void org_kde_plasma_window_geometry(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
    void org_kde_plasma_window_virtual_desktop_entered(const QString &id) override { desktops.insert(id); m_tracker->desktopsChanged(); }
    void org_kde_plasma_window_virtual_desktop_left(const QString &id) override { desktops.remove(id); m_tracker->desktopsChanged(); }

private:
    WindowTracker *m_tracker;
};
