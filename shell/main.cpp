// shelf-shell: one process hosting every shell surface as a layer-shell window (IDEA.md 3).

#include <LayerShellQt/window.h>
#include <KWindowEffects>

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QSet>
#include <QElapsedTimer>
#include <QMutex>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QThread>
#include <QTimer>

#include <malloc.h>

#include <csignal>
#include <cstdio>

#include "weather.h"
#include "backend/appmenu.h"
#include "backend/appinfo.h"
#include "backend/apps.h"
#include "backend/recentitems.h"
#include "backend/alerts.h"
#include "backend/cclayout.h"
#include "backend/controldetails.h"
#include "backend/displaylink.h"
#include "backend/displaywake.h"
#include "backend/hovertext.h"
#include "backend/speech.h"
#include "backend/lockfeed.h"
#include "backend/loginlog.h"
#include "backend/userswitch.h"
#include "backend/mainscreen.h"
#include "backend/nowplaying.h"
#include "backend/musiclink.h"
#include "backend/musicservice.h"
#include "backend/songbanner.h"
#include "backend/windows.h"
#include "backend/screenmodel.h"
#include "backend/screenshare.h"
#include "backend/launcherentries.h"
#include "backend/nightuntil.h"
#include "backend/jarvis.h"
#include "backend/minuteclock.h"
#include "backend/notifications.h"
#include "backend/phoneclipboard.h"
#include "phonestate.h"
#include "backend/recentitems.h"
#include "backend/screenshots.h"
#include "backend/settings.h"
#include "backend/shellstate.h"
#include "backend/widgets.h"
#include "backend/widgetsources.h"
#include "backend/windowthumbs.h"
#include "backend/statusitems.h"
#include "backend/surfacememory.h"
#include "backend/systemnotices.h"
#include "backend/backgrounditems.h"
#include "backend/launch.h"
#include "backend/sleepreport.h"
#include "backend/prewarm.h"
#include "backend/kwinwatch.h"
#include "backend/filesaver.h"
#include "shelf_tokens.h"
#include "backend/startguard.h"
#include "backend/startup.h"
#include "backend/wakewatch.h"
#include "backend/wallpaperprovider.h"
#include "backend/weather.h"
#include "backend/clipboardhistory.h"
#include "backend/emojipicker.h"
#include "providers.h"

using namespace Qt::StringLiterals;

namespace {

// QML: LayerShell.configure(window, scope, edges, exclusiveZone, layer, keyboard, margins)
//      LayerShell.setBlurRect(window, x, y, w, h)   glass only behind that rect (shelf-glass masks to it)
class LayerConfigurator : public QObject
{
    Q_OBJECT
    // how long a closed panel stays ready before it is taken down (OnDemand.qml, SurfaceMemory)
    Q_PROPERTY(int panelKeepMs READ panelKeepMs CONSTANT)
    Q_PROPERTY(int panelRebuilds READ panelRebuilds CONSTANT)   // and how often, before it stays for good
    // The display that was clicked last (its bar, Dock or desktop): what that click opens opens there. "" = the main one.
    // The menu bar hides on the desktop: no surface keeps its strip free, and what hangs below it (menus, Control Center,
    // Notification Center) has to do that itself.
    Q_PROPERTY(bool barAway READ barAway WRITE setBarAway NOTIFY barAwayChanged)
    Q_PROPERTY(QString popupScreen MEMBER m_popupScreen NOTIFY popupScreenChanged)
public:
    bool barAway() const { return m_barAway; }
    void setBarAway(bool on)
    {
        if (on == m_barAway)
            return;
        m_barAway = on;
        for (const QPointer<QQuickWindow> &w : std::as_const(m_windows))
            if (w && w->property("_shelfBelowBar").toBool())
                setMargins(w, w->property("_shelfMargins").toMap());
        Q_EMIT barAwayChanged();
    }
    int panelKeepMs() const { return SurfaceMemory::rareMs(); }
    int panelRebuilds() const { return SurfaceMemory::lettingGo; }
    void renewSurfaces() { m_memory.renew(); }
    explicit LayerConfigurator(bool windowed, QObject *parent = nullptr)
        : QObject(parent), m_windowed(windowed)
    {
        // A display is going away: hide every Shelf surface on it before Qt moves those windows to another screen
        // (Qt emits screenRemoved first for exactly this). Re-pinning a still-mapped layer surface to another output
        // while its QScreen is being torn down crashed the shell (double free) when a monitor was unplugged.
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *gone) {
            bool lost = false;
            for (const QPointer<QQuickWindow> &w : std::as_const(m_windows)) {
                if (!w || w->screen() != gone)
                    continue;
                lost = lost || (w->isVisible() && !w->property("_shelfPerScreen").toBool());
                if (KWinWatch::reconnecting())   // KWin is back and Qt's stand-in for a display goes: hiding now crashed in QWaylandWindow
                    QMetaObject::invokeMethod(w.data(), &QWindow::hide, Qt::QueuedConnection);
                else
                    w->hide();
            }
            if (lost)   // once the screen is gone for good
                QMetaObject::invokeMethod(this, &LayerConfigurator::popupLost, Qt::QueuedConnection);
        });
    }

    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::MouseButtonPress && o->property("_shelfPerScreen").toBool())   // before the window's own items see it
            if (auto *w = qobject_cast<QQuickWindow *>(o); w && w->screen())
                Q_EMIT pressedOn(w->screen()->name());
        // KWin closes the surfaces of a display that goes, now and then before Qt says that the display is gone
        if (e->type() == QEvent::Close && !o->property("_shelfPerScreen").toBool())
            QMetaObject::invokeMethod(this, &LayerConfigurator::popupLost, Qt::QueuedConnection);
        return QObject::eventFilter(o, e);
    }

    Q_INVOKABLE void configure(QQuickWindow *w, const QString &scope, const QStringList &edges, int exclusiveZone,
                               const QString &layer, const QString &keyboard, const QVariantMap &margins = {})
    {
        if (w)
            m_memory.watch(w);
        if (!w || m_windowed)
            return; // --windowed: plain toplevels for development under any compositor
        auto *lw = LayerShellQt::Window::get(w);
        // Pin the surface to the screen QML gave the window. Left alone, every per-screen surface (desktop, menu bar,
        // Dock) landed on the first output: two of each stacked on screen 1, screen 2 black. Qt re-homes a window to
        // the screen under its position before mapping it, and a fresh window sits at (0,0), which is screen 1. So
        // move it to its screen's origin as well (keeps that screen's scale).
        auto pin = [w, lw](QScreen *s) {
            if (!s)
                return;
            w->setPosition(s->geometry().topLeft());
            lw->setScreen(s);
        };
        pin(w->screen());
        // Later screen changes (QML moving a popup to a new main display) apply on the next show: Qt re-creates the
        // layer surface every time the window is shown. Only hidden windows follow; a mapped surface is never moved
        // (its screen is about to disappear, see the constructor). With the position pinned, Qt doesn't re-home it.
        if (!w->property("_shelfScreenPinned").toBool()) {
            w->setProperty("_shelfScreenPinned", true);
            m_windows.append(w);
            w->installEventFilter(this);
            w->setProperty("_shelfPerScreen", scope.startsWith(u"shelf-menubar") || scope == u"shelf-dock" || scope == u"shelf-desktop" || scope.startsWith(u"shelf-space:"));
            connect(w, &QWindow::screenChanged, lw, [w, pin](QScreen *s) {
                if (!w->isVisible())
                    pin(s);
            });
        }
        LayerShellQt::Window::Anchors a;
        if (edges.contains(u"top"_s)) a |= LayerShellQt::Window::AnchorTop;
        if (edges.contains(u"bottom"_s)) a |= LayerShellQt::Window::AnchorBottom;
        if (edges.contains(u"left"_s)) a |= LayerShellQt::Window::AnchorLeft;
        if (edges.contains(u"right"_s)) a |= LayerShellQt::Window::AnchorRight;
        lw->setAnchors(a);
        lw->setScope(scope);
        lw->setExclusiveZone(exclusiveZone);
        lw->setLayer(layer == u"overlay"_s ? LayerShellQt::Window::LayerOverlay
                   : layer == u"bottom"_s  ? LayerShellQt::Window::LayerBottom
                   : layer == u"background"_s ? LayerShellQt::Window::LayerBackground
                                               : LayerShellQt::Window::LayerTop);
        setKeyboard(w, keyboard);
        w->setProperty("_shelfBelowBar", exclusiveZone == 0 && edges.contains(u"top"_s) && edges.contains(u"bottom"_s));
        setMargins(w, margins);
    }

    // The Dock changes its exclusive zone when its size changes (Settings > Desktop & Dock > Size).
    Q_INVOKABLE void setExclusiveZone(QQuickWindow *w, int zone)
    {
        if (!w || m_windowed)
            return;
        LayerShellQt::Window::get(w)->setExclusiveZone(zone);
    }

    Q_INVOKABLE void setMargins(QQuickWindow *w, const QVariantMap &m)
    {
        if (!w || m_windowed)
            return;
        w->setProperty("_shelfMargins", m);
        const int bar = m_barAway && w->property("_shelfBelowBar").toBool() ? int(shelf::tokens::menuBarHeight) : 0;
        LayerShellQt::Window::get(w)->setMargins(QMargins(m.value(u"left"_s).toInt(), m.value(u"top"_s).toInt() + bar,
                                                          m.value(u"right"_s).toInt(), m.value(u"bottom"_s).toInt()));
    }

    // "none" | "exclusive" | "ondemand"
    Q_INVOKABLE void setKeyboard(QQuickWindow *w, const QString &mode)
    {
        if (!w || m_windowed)
            return;
        LayerShellQt::Window::get(w)->setKeyboardInteractivity(
            mode == u"exclusive"_s ? LayerShellQt::Window::KeyboardInteractivityExclusive
            : mode == u"ondemand"_s ? LayerShellQt::Window::KeyboardInteractivityOnDemand
                                     : LayerShellQt::Window::KeyboardInteractivityNone);
    }

    // Several glass rects at once (tiled surfaces such as Control Center): [{x, y, width, height}, ...]
    Q_INVOKABLE void setBlurRects(QQuickWindow *w, const QVariantList &rects)
    {
        if (!w)
            return;
        QRegion region;
        for (const QVariant &v : rects) {
            const QRectF r = v.toRectF();
            if (r.width() > 0 && r.height() > 0)
                region += r.toAlignedRect();
        }
        // An empty region means "the whole window" to KWindowEffects: nothing to blur must disable blur instead
        // (an empty Notification Center otherwise frosted the entire screen).
        applyBlur(w, region);
    }

    // Input only inside this rect; the rest of the surface lets clicks through (Dock headroom, IDEA.md 5.2).
    // An empty rect (0x0) removes the mask: the whole surface takes input again. (-1, -1, 1, 1) = none of it.
    Q_INVOKABLE void setInputRect(QQuickWindow *w, qreal x, qreal y, qreal width, qreal height)
    {
        if (!w)
            return;
        // Qt Wayland commits the surface on every setMask, outside the render thread's frame: repeating the same
        // region each frame (the Dock while magnifying) cost frames for nothing, so drop repeats.
        const QRegion mask(QRectF(x, y, width, height).toAlignedRect());
        if (w->property("_shelfMaskSet").toBool() && w->mask() == mask)
            return;
        w->setProperty("_shelfMaskSet", true);
        w->setMask(mask);
    }

    Q_INVOKABLE void setBlurRect(QQuickWindow *w, qreal x, qreal y, qreal width, qreal height)
    {
        if (!w)
            return;
        const QRect r = QRectF(x, y, width, height).toAlignedRect();
        applyBlur(w, QRegion(r));   // empty would mean whole window: disables instead
    }

    // Open/close motion of the surface's glass: the compositor draws the blur behind setBlurRect(s), so a QML fade or
    // zoom of the panel would leave it behind at full strength. shelf-glass draws it at `opacity` and scaled by
    // `scale` around (originX, originY) in window coordinates (negative = centre of the glass region) until (1, 1).
    // Call once per animation frame (GlassMotion.qml coalesces); repeats of the last values are dropped.
    // withFrame: hand them over once the frame that draws the same values has been committed; at once, they arrive
    // before it and the glass runs a frame ahead of the panel (18 px at the start of Spotlight's zoom).
    Q_INVOKABLE void setGlassMotion(QQuickWindow *w, qreal opacity, qreal scale, qreal originX = -1, qreal originY = -1,
                                    bool withFrame = false)
    {
        if (!w || m_windowed || !QDBusConnection::sessionBus().isConnected())
            return;
        const QString scope = LayerShellQt::Window::get(w)->scope();
        if (scope.isEmpty())
            return;
        tellGlass(w, scope, u"SetSurfaceMotion"_s, {scope, double(opacity), double(scale), double(originX), double(originY)}, withFrame);
    }

    // Opacity of one glass tile of a tiled surface, counted from the top (Spotlight: 0 = pill, 1 = results panel): a
    // panel that fades in while the rest of the surface stands. Set it before the tile's rect joins setBlurRects, or
    // the tile's first frame is full-strength blur.
    Q_INVOKABLE void setGlassTileOpacity(QQuickWindow *w, int tile, qreal opacity)
    {
        if (!w || m_windowed || !QDBusConnection::sessionBus().isConnected())
            return;
        const QString scope = LayerShellQt::Window::get(w)->scope();
        tellGlass(w, scope + u'#' + QString::number(tile), u"SetTileOpacity"_s, {scope, tile, double(opacity)}, true);
    }

    // Every glass tile but the one under (x, y): the grid fading while one of its tiles opens up (Control Center).
    Q_INVOKABLE void setOtherGlassTilesOpacity(QQuickWindow *w, qreal x, qreal y, qreal opacity)
    {
        if (!w || m_windowed || !QDBusConnection::sessionBus().isConnected())
            return;
        const QString scope = LayerShellQt::Window::get(w)->scope();
        if (opacity >= 1)
            x = y = 0;
        tellGlass(w, scope + u"#others"_s, u"SetOtherTilesOpacity"_s, {scope, double(x), double(y), double(opacity)}, true);
    }

Q_SIGNALS:
    void pressedOn(const QString &screen);
    void popupScreenChanged();
    void barAwayChanged();
    // popups are about to change displays: a mapped surface can't, so those still fading out go at once
    void popupsMoving();
    // the display of an open panel is gone and the panel with it, but not what says that it is open
    void popupLost();

private:
    QString m_popupScreen;
    bool m_barAway = false;
    // The blur region is double-buffered surface state: it lands with the next wl_surface.commit. While a window
    // animates, the frame in flight on the render thread still holds the PREVIOUS animation state (ShelfKit's driver
    // advances right after a frame starts), so a region set at once arrived one frame before its content: sliding
    // banners and the growing Spotlight panel showed their glass a frame ahead. So while frames are being swapped,
    // hand the region over after the in-flight frame's swap; it then rides with the commit of the matching content.
    // An idle window (no frame for a while) gets it at once, which is the same thing.
    void applyBlur(QQuickWindow *w, const QRegion &region)
    {
        if (!w->property("_shelfBlurHooked").toBool()) {
            w->setProperty("_shelfBlurHooked", true);
            connect(w, &QQuickWindow::frameSwapped, this, [this, w] {
                m_lastSwap[w].start();
                const auto it = m_pendingBlur.find(w);
                if (it == m_pendingBlur.end())
                    return;
                const QRegion r = *it;
                m_pendingBlur.erase(it);
                KWindowEffects::enableBlurBehind(w, !r.isEmpty(), r);
                w->update();   // a commit to carry it if nothing else changes
            }, Qt::QueuedConnection);
            connect(w, &QObject::destroyed, this, [this, w] {
                m_pendingBlur.remove(w);
                m_lastSwap.remove(w);
            });
        }
        const auto swap = m_lastSwap.constFind(w);
        const bool animating = w->isExposed() && swap != m_lastSwap.cend() && swap->isValid() && swap->elapsed() < 40;
        if (animating) {
            m_pendingBlur.insert(w, region);
            w->update();   // the animation may have just drawn its last frame: without another one the old glass stayed
            return;
        }
        m_pendingBlur.remove(w);
        KWindowEffects::enableBlurBehind(w, !region.isEmpty(), region);
        // It counts from the next commit, and a surface at rest makes none. Without one KWin knew no region and blurred the whole
        // surface: everything above the Dock of a display that had come back, one time in ten.
        w->update();
    }
    // One call to shelf-glass per value (`key`); repeats of the last one are dropped.
    struct GlassCall {
        QString method;
        QVariantList args;
    };
    using GlassCalls = QHash<QString, GlassCall>;
    void tellGlass(QQuickWindow *w, const QString &key, const QString &method, const QVariantList &args, bool withFrame)
    {
        if (!withFrame || !w->isExposed()) {   // nothing on screen yet: it has to be there before the surface is
            if (const auto it = m_glassNext.find(w); it != m_glassNext.end())
                it->remove(key);
            sendGlass(key, {method, args});
            return;
        }
        if (!w->property("_shelfGlassHooked").toBool()) {
            w->setProperty("_shelfGlassHooked", true);
            // sync: the render thread takes over the item values, this thread waits: what is set now is what it draws
            connect(w, &QQuickWindow::beforeSynchronizing, this, [this, w] {
                GlassCalls next;
                if (const auto it = m_glassNext.find(w); it != m_glassNext.end())
                    next = std::exchange(*it, {});
                const QMutexLocker lock(&m_glassMutex);
                m_glassDrawn[w].insert(next);
            }, Qt::DirectConnection);
            connect(w, &QQuickWindow::frameSwapped, this, [this, w] {
                GlassCalls drawn;
                {
                    const QMutexLocker lock(&m_glassMutex);
                    if (const auto it = m_glassDrawn.find(w); it != m_glassDrawn.end())
                        drawn = std::exchange(*it, {});
                }
                if (!drawn.isEmpty())
                    QMetaObject::invokeMethod(this, [this, drawn] {
                        for (const auto &[key, call] : drawn.asKeyValueRange())
                            sendGlass(key, call);
                    }, Qt::QueuedConnection);
            }, Qt::DirectConnection);
            connect(w, &QObject::destroyed, this, [this, w] {
                m_glassNext.remove(w);
                const QMutexLocker lock(&m_glassMutex);
                m_glassDrawn.remove(w);
            });
        }
        m_glassNext[w].insert(key, {method, args});
        w->update();
    }
    void sendGlass(const QString &key, const GlassCall &c)
    {
        if (m_glassSent.value(key) == c.args)
            return;
        m_glassSent.insert(key, c.args);
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.shelf.Glass"_s, c.method);
        call.setArguments(c.args);
        call.setAutoStartService(false);
        QDBusConnection::sessionBus().call(call, QDBus::NoBlock);   // older shelf-glass: ignored error reply
    }
    QHash<QQuickWindow *, GlassCalls> m_glassNext;    // set by QML, not drawn yet (GUI thread, or while it waits in sync)
    QHash<QQuickWindow *, GlassCalls> m_glassDrawn;   // in the frame being rendered
    QMutex m_glassMutex;
    QHash<QString, QVariantList> m_glassSent;
    QHash<QQuickWindow *, QRegion> m_pendingBlur;
    QHash<QQuickWindow *, QElapsedTimer> m_lastSwap;

    bool m_windowed;
    SurfaceMemory m_memory;
    QList<QPointer<QQuickWindow>> m_windows;   // every configured surface, for screenRemoved
};

// One shell per session. A second shelf-shell (a dev build left running across a logout while the user manager
// lingers, a manual start) used to put up a second menu bar and Dock and wait for the name. Now whoever owns
// org.shelf.Shell keeps the surfaces: the newcomer exits with a message, or with --replace asks the running shell to
// quit (org.shelf.Shell.Quit; SIGTERM to the owner for builds without it) and takes the name over.
// Returns true when this process owns org.shelf.Shell (or there is no session bus at all).
bool claimShell(bool replace)
{
    const QString name = u"org.shelf.Shell"_s;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return true;
    auto *iface = bus.interface();
    // replaceable: a shell the kernel holds on to (a disk or a driver that doesn't answer) keeps its name even after SIGKILL
    const auto tryClaim = [&](bool take = false) {
        const auto r = iface->registerService(name, take ? QDBusConnectionInterface::ReplaceExistingService : QDBusConnectionInterface::DontQueueService,
                                              QDBusConnectionInterface::AllowReplacement);
        return r.isValid() && r.value() == QDBusConnectionInterface::ServiceRegistered;
    };
    if (tryClaim())
        return true;
    const uint pid = iface->servicePid(name).value();
    if (!replace) {
        fprintf(stderr, "shelf-shell: another shell (pid %u) already owns org.shelf.Shell; not starting a second menu "
                        "bar and Dock. Run shelf-shell --replace to take over.\n", pid);
        return false;
    }
    fprintf(stderr, "shelf-shell: --replace: asking the running shell (pid %u) to quit\n", pid);
    const auto reply = bus.call(QDBusMessage::createMethodCall(name, u"/Shell"_s, name, u"Quit"_s), QDBus::Block, 2000);
    if (reply.type() == QDBusMessage::ErrorMessage && pid > 1 && pid != uint(QCoreApplication::applicationPid()))
        ::kill(pid_t(pid), SIGTERM);   // a shell from before Quit existed
    // One that answered is alive and may still be saving on a slow disk (FileSaver::EndMs); one that didn't has 5.6 s
    const int kill = reply.type() == QDBusMessage::ErrorMessage ? 55 : 115;
    for (int i = 0; i < kill + 25; ++i) {
        QThread::msleep(100);
        if (tryClaim())
            return true;
        if (i == kill && pid > 1 && pid != uint(QCoreApplication::applicationPid()) && iface->servicePid(name).value() == pid)
            ::kill(pid_t(pid), SIGKILL);   // it hangs: better none of it than a login without a menu bar and Dock
    }
    // Killed 2.4 s ago and still there: it draws nothing any more and answers nobody
    if (pid > 1 && pid != uint(QCoreApplication::applicationPid()) && iface->servicePid(name).value() == pid && tryClaim(true)) {
        fprintf(stderr, "shelf-shell: --replace: pid %u is stuck in the kernel; taking org.shelf.Shell from it\n", pid);
        return true;
    }
    fprintf(stderr, "shelf-shell: --replace: pid %u still owns org.shelf.Shell; giving up\n", pid);
    return false;
}

// The end of a shell, before anything is torn down: that can take seconds on a busy computer (closing each of its file watchers
// waits for a kernel thread that serves everybody), and the next shell must get the screen and every name at once, not one by one.
// false: the disk doesn't answer, so not everything is saved. Then this shell keeps its name: the next one has to wait or kill it
// before it takes over, so nothing old is ever written over what the next one saved.
bool letGo()
{
    for (QWindow *w : QGuiApplication::topLevelWindows())
        w->hide();
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance()); app && QGuiApplication::platformName().startsWith(u"wayland"_s))
        app->sendPostedEvents();
    if (!FileSaver::stop(FileSaver::EndMs))
        return false;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return true;
    for (const QString &name : {u"org.freedesktop.Notifications"_s, u"com.canonical.AppMenu.Registrar"_s, u"org.kde.LogoutPrompt"_s,
                                u"com.canonical.Unity"_s, u"org.kde.StatusNotifierHost-%1"_s.arg(QCoreApplication::applicationPid()),
                                u"org.shelf.Shell"_s})   // the shell's own last: it is what the next one waits for
        bus.unregisterService(name);
    return true;
}

// Shelf's logins have no splash (plasma-ksplash.service.d/shelf.conf). Should there be one all the same, it lies over everything for
// 30 s unless it is told that the desktop is there: it quits after its 6th stage, and plasmashell normally sends that. It may also
// come up only after the desktop, so its name is watched for as long as such a splash could last.
void endSplash()
{
    const QString name = u"org.kde.KSplash"_s;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return;
    auto tell = [name] {
        auto msg = QDBusMessage::createMethodCall(name, u"/KSplash"_s, name, u"setStage"_s);
        msg << u"desktop"_s;
        msg.setAutoStartService(false);
        QDBusConnection::sessionBus().asyncCall(msg);
    };
    auto *watcher = new QDBusServiceWatcher(name, bus, QDBusServiceWatcher::WatchForRegistration, qApp);
    QObject::connect(watcher, &QDBusServiceWatcher::serviceRegistered, qApp, tell);
    QTimer::singleShot(40'000, watcher, &QObject::deleteLater);
    if (bus.interface()->isServiceRegistered(name))
        tell();
}

// --open <what> and org.shelf.ShellDev.Open: show one surface by name (harness)
void openSurface(QQmlEngine *engine, const QString &what)
{
    auto *state = engine->singletonInstance<ShellState *>(u"ShelfShell"_s, u"ShellState"_s);
    if (!state)
        return;
    auto *ccLayout = engine->singletonInstance<CCLayout *>(u"ShelfShell"_s, u"CCLayout"_s);
    auto *widgets = engine->singletonInstance<WidgetsModel *>(u"ShelfShell"_s, u"WidgetsModel"_s);
    auto *engineDetails = engine->singletonInstance<ControlDetails *>(u"ShelfShell"_s, u"ControlDetails"_s);
    auto *info = engine->singletonInstance<AppInfo *>(u"ShelfShell"_s, u"AppInfo"_s);
    auto *appsModel = engine->singletonInstance<AppsModel *>(u"ShelfShell"_s, u"AppsModel"_s);
    if (what.startsWith(u"spotlight"_s)) state->ShowSpotlight(what.section(u':', 1));
    else if (what.startsWith(u"jarvis"_s)) state->ShowJarvis(what.section(u':', 1));
    else if (what.startsWith(u"write:"_s)) state->WriteWithJarvis(what.section(u':', 1));
    else if (what == u"emoji"_s) engine->singletonInstance<EmojiPicker *>(u"ShelfShell"_s, u"EmojiPicker"_s)->toggle();
    else if (what == u"voice"_s) state->VoiceKey(true);   // push-to-talk held (needs the daemon)
    else if (what == u"cc"_s) state->setControlCenterOpen(true);
    else if (what.startsWith(u"cc:"_s)) {   // a module's detail: cc:wifi, cc:bluetooth, cc:focus, cc:sound, cc:keylight
        state->setControlCenterOpen(true);
        if (engineDetails) engineDetails->setOpen(what.section(u':', 1));
    }
    else if (what == u"cc-edit"_s) { state->setControlCenterOpen(true); if (ccLayout) ccLayout->setEditing(true); }
    else if (what.startsWith(u"about:"_s) && info && appsModel) {
        const QString id = what.section(u':', 1);
        const QVariantMap a = appsModel->windowApp(id);
        info->show(id, appsModel->desktopFileForAppId(id), a.value(u"name"_s, id).toString(), a.value(u"icon"_s, id).toString());
    }
    else if (what == u"nc"_s) state->setNotificationCenterOpen(true);
    else if (what == u"hud"_s) state->ShowHud(u"volume"_s, 0.62);
    else if (what.startsWith(u"apps"_s)) { state->setAppsCategory(what.section(u':', 1)); state->setAppsOpen(true); }
    else if (what.startsWith(u"menu:"_s)) state->setOpenMenu(what.section(u':', 1));
    else if (what.startsWith(u"stack:"_s)) state->OpenStack(what.section(u':', 1));
    else if (what.startsWith(u"stackmenu:"_s)) state->DockMenu(what.section(u':', 1));
    else if (what == u"empty-trash"_s) state->emptyTrash();
    else if (what == u"forcequit"_s) state->showForceQuit();
    else if (what == u"empty-trash!"_s) { state->emptyTrash(); state->commitSession(); }   // harness: confirm too
    // widget editing: widgets-edit / widgets-gallery[:<kind>] open the gallery for the desktop, widgets-nc
    // from Notification Center; widgets-desktop just shows the (persisted) desktop
    else if (what.startsWith(u"widgets-"_s) && widgets) {
        if (what == u"widgets-nc"_s) { state->setNotificationCenterOpen(true); widgets->openEditor(u"nc"_s); }
        else if (what.startsWith(u"widgets-config:"_s)) {   // Edit "<kind>" sheet of the first such widget
            for (const auto &w : widgets->items())
                if (w.kind == what.section(u':', 1) || u'#' + QString::number(w.uid) == what.section(u':', 1)) { widgets->configure(w.uid, -1, -1); break; }
        }
        else if (what.startsWith(u"widgets-edit"_s) || what.startsWith(u"widgets-gallery"_s)) {
            widgets->openEditor(u"desktop"_s);
            widgets->setProperty("galleryCategory", what.section(u':', 1));
        }
    }
}

// org.shelf.ShellDev /Dev (only with SHELF_DEV_INPUT=1, in the nested harness): opens and closes any surface and
// reports what the process holds, for tools/dev/shell-perf.sh.
class DevControl : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.ShellDev")
public:
    DevControl(QQmlEngine *engine, QObject *parent) : QObject(parent), m_engine(engine) {}

public Q_SLOTS:
    Q_SCRIPTABLE void Open(const QString &what)
    {
        if (what == u"select"_s) {
            if (auto *s = m_engine->singletonInstance<Screenshots *>(u"ShelfShell"_s, u"Screenshots"_s))
                s->beginSelection();
            return;
        }
        openSurface(m_engine, what);
    }
    // What of a visible surface lies outside its window, where nobody can see or click it: texts, pictures, click areas and
    // drawn shapes, less what a list or another clipping item hides anyway (tools/dev/panel-fit.py)
    Q_SCRIPTABLE QStringList Outside() const
    {
        QStringList out;
        for (QWindow *w : QGuiApplication::topLevelWindows()) {
            auto *q = qobject_cast<QQuickWindow *>(w);
            if (!q || !q->isVisible())
                continue;
            const QRectF room(0, 0, q->width(), q->height());
            const std::function<void(QQuickItem *, QRectF)> walk = [&](QQuickItem *item, QRectF clip) {
                if (!item->isVisible() || item->opacity() < 0.05)
                    return;
                const QRectF all = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                if (item->clip())
                    clip = clip.intersected(all);
                const QRectF seen = all.intersected(clip);
                const bool content = item->inherits("QQuickText") || item->inherits("QQuickImage") || item->inherits("QQuickTextInput")
                    || (item->inherits("QQuickMouseArea") && item->isEnabled()) || (item->inherits("QQuickRectangle") && item->property("color").value<QColor>().alpha() > 0);
                const bool backdrop = seen.width() >= room.width() && seen.height() >= room.height();
                if (content && !backdrop && seen.width() > 0 && seen.height() > 0 && !room.adjusted(-2, -2, 2, 2).contains(seen)) {
                    const QString text = item->property("text").toString();
                    out << QStringLiteral("%1 %2 \"%3\" %4,%5 %6x%7 in %8x%9").arg(QString::fromLatin1(q->metaObject()->className()).section(u"_QML"_s, 0, 0),
                        QString::fromLatin1(item->metaObject()->className()).section(u"_QML"_s, 0, 0), text.left(40)).arg(qRound(seen.x())).arg(qRound(seen.y()))
                        .arg(qRound(seen.width())).arg(qRound(seen.height())).arg(q->width()).arg(q->height());
                }
                const auto children = item->childItems();
                for (QQuickItem *c : children)
                    walk(c, clip);
            };
            walk(q->contentItem(), QRectF(-1e6, -1e6, 2e6, 2e6));
        }
        return out;
    }
    Q_SCRIPTABLE void Close()
    {
        if (auto *s = m_engine->singletonInstance<ShellState *>(u"ShelfShell"_s, u"ShellState"_s)) {
            s->CloseAll();
            s->cancelSession();
        }
        if (auto *w = m_engine->singletonInstance<WidgetsModel *>(u"ShelfShell"_s, u"WidgetsModel"_s)) {
            w->endConfigure();
            w->setEditing(false);
        }
        if (auto *j = m_engine->singletonInstance<Jarvis *>(u"ShelfShell"_s, u"Jarvis"_s))
            j->setWriteOpen(false);
        if (auto *a = m_engine->singletonInstance<AppInfo *>(u"ShelfShell"_s, u"AppInfo"_s))
            a->close();
        if (auto *s = m_engine->singletonInstance<Screenshots *>(u"ShelfShell"_s, u"Screenshots"_s))
            s->cancelSelection();
        for (QWindow *w : QGuiApplication::topLevelWindows())   // Force Quit has no state outside its own window
            if (w->metaObject()->indexOfMethod("close_()") >= 0)
                QMetaObject::invokeMethod(w, "close_");
    }
    // {arena, used, free, mmapped (bytes, glibc), windows, shown, items, objects}; collects QML garbage first
    Q_SCRIPTABLE QString Stats()
    {
        m_engine->collectGarbage();
        const struct mallinfo2 m = mallinfo2();
        int windows = 0, shown = 0;
        qint64 items = 0, objects = 0;
        for (QWindow *w : QGuiApplication::topLevelWindows()) {
            ++windows;
            shown += w->isVisible();
            if (auto *q = qobject_cast<QQuickWindow *>(w))
                items += countItems(q->contentItem());
            objects += w->findChildren<QObject *>().size();
        }
        return QStringLiteral("{\"arena\":%1,\"used\":%2,\"free\":%3,\"mmapped\":%4,\"windows\":%5,\"shown\":%6,\"items\":%7,\"objects\":%8}")
            .arg(m.arena).arg(m.uordblks).arg(m.fordblks).arg(m.hblkhd).arg(windows).arg(shown).arg(items).arg(objects);
    }
    // "title items shown" per window: which panel keeps how much
    Q_SCRIPTABLE QStringList Windows()
    {
        QStringList r;
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (auto *q = qobject_cast<QQuickWindow *>(w))
                r << QStringLiteral("%1 %2 %3").arg(q->title()).arg(countItems(q->contentItem())).arg(q->isVisible());
        return r;
    }

private:
    static qint64 countItems(QQuickItem *i)
    {
        qint64 n = 1;
        for (QQuickItem *c : i->childItems())
            n += countItems(c);
        return n;
    }
    QQmlEngine *m_engine;
};

} // namespace

int main(int argc, char *argv[])
{
    QElapsedTimer startup;
    startup.start();
    LoginLog login;
    SurfaceMemory::configureProcess();
    // The session's own start only (shelf-shell --replace): --help and the like end inside QCommandLineParser
    const bool session = argc == 2 && qstrcmp(argv[1], "--replace") == 0;
    StartGuard guard;
    if (session) {
        guard.begin();
        guard.watch();
        if (guard.software()) {
            qWarning("the last starts ended before the desktop was there: drawing without the graphics card");
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        } else if (!guard.careful() && qEnvironmentVariable("SHELF_PREWARM") != u"0") {   // 0: to compare
            Prewarm::start();
        }
    }
    QGuiApplication app(argc, argv);
    login.mark("KWin answered");
    if (session) {
        guard.connected();
        KWinWatch::install([] { StartGuard().shown(); FileSaver::flush(1000); });   // KWin's crash, not the driver's
    }
    const auto leave = [&guard, session](int code) {   // a way out that isn't a crash
        if (session)
            guard.shown();
        return Prewarm::finish(code);
    };
    QGuiApplication::setApplicationName(u"shelf-shell"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.shell"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    // Hebrew, Arabic, Persian, ...: the surfaces that can be mirrored ask Application.layoutDirection
    QGuiApplication::setLayoutDirection(QLocale(QLocale::system().uiLanguages().value(0)).textDirection());

    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption windowed(u"windowed"_s, u"Run surfaces as normal windows (development)."_s);
    QCommandLineOption grab(u"grab"_s, u"Save every surface as PNG into <dir> after 1.5 s, then exit (dev/visual tests)."_s, u"dir"_s);
    QCommandLineOption demo(u"demo"_s, u"Demo content (sample Now Playing etc.) for visual tests."_s);
    QCommandLineOption open(u"open"_s, u"Open a surface at start: spotlight[:query] | jarvis[:question] | write:<text> | emoji | voice | apps[:category] | cc | cc-edit | nc | hud | menu:<name> | about:<app id> | widgets-edit[:<kind>] | widgets-nc | widgets-config:<kind>."_s, u"what"_s);
    QCommandLineOption dark(u"dark"_s, u"Switch to Dark Mode (the default)."_s);
    QCommandLineOption light(u"light"_s, u"Switch to Light Mode."_s);
    QCommandLineOption replace(u"replace"_s, u"Ask the running shell to quit and take over its surfaces."_s);
    p.addOptions({windowed, grab, demo, open, dark, light, replace});
    p.process(app);
    // Real surfaces need org.shelf.Shell. Development runs (--windowed, --grab: CTest's qml-smoke, visual grabs) may
    // run next to the live shell; they never own its name or shortcuts (ShellState).
    if (!p.isSet(windowed) && !p.isSet(grab) && !claimShell(p.isSet(replace)))
        return leave(p.isSet(replace) ? 1 : 0);   // 0: systemd's Restart=on-failure must not retry a shell that stepped aside

    if (!p.isSet(windowed) && !p.isSet(grab))
        FileSaver::start();
    ShellState::setDemoMode(p.isSet(demo));
    // Qt/KDE apps only export a global menu when an AppMenu registrar is on the bus (see appmenu.h).
    new AppMenuRegistrar(&app);
    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.addImageProvider(u"wallpaper"_s, new WallpaperProvider);
    engine.addImageProvider(u"windowthumb"_s, new WindowThumbProvider);   // Dock minimized-window tiles
    engine.addImageProvider(u"statusitem"_s, new StatusItemIconProvider);   // other apps' menu bar extras
    auto *cfg = new LayerConfigurator(p.isSet(windowed), &app);
    KWinWatch::whenBack([cfg] { cfg->renewSurfaces(); });
    engine.rootContext()->setContextProperty(u"LayerShell"_s, cfg);
    engine.rootContext()->setContextProperty(u"shellWindowed"_s, p.isSet(windowed));
    engine.rootContext()->setContextProperty(u"MainScreen"_s, new MainScreen(&app));
    engine.rootContext()->setContextProperty(u"ScreenModel"_s, new ScreenModel(&app));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    const qint64 beforeLoad = startup.elapsed();
    if (!p.isSet(windowed) && !p.isSet(grab))
        Startup::expect(&app, 2000);
    if (session)   // no screen that draws, but it runs
        QTimer::singleShot(10'000, &app, [&guard] {
            guard.shown();
            KWinWatch::settled();
        });
    MusicService::chosen() = ShellSettings::create(nullptr, nullptr)->musicService();   // before the Dock asks which apps there are
    engine.loadFromModule(u"ShelfShell"_s, u"Main"_s);
    login.mark("surfaces built");
    // SHELF_TRACE_STARTUP=1: when each surface first reaches the screen (startup budget, IDEA.md 11.1)
    if (qEnvironmentVariableIsSet("SHELF_TRACE_STARTUP")) {
        qInfo("startup: app %lld ms, QML loaded %lld ms", beforeLoad, startup.elapsed());
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (auto *qw = qobject_cast<QQuickWindow *>(w)) {
                auto conn = std::make_shared<QMetaObject::Connection>();
                *conn = QObject::connect(qw, &QQuickWindow::frameSwapped, qw, [qw, conn, &startup] {
                    qInfo("startup: %s first frame %lld ms", qPrintable(qw->title()), startup.elapsed());
                    QObject::disconnect(*conn);
                });
            }
    }

    // The login is over once desktop, menu bar and Dock are on every display, with the wallpaper
    {
        struct Pending {
            QSet<QString> kinds{u"shelf-desktop"_s, u"shelf-menubar"_s, u"shelf-dock"_s};
            int windows = 0;
            bool over = false;
        };
        auto pending = std::make_shared<Pending>();
        auto desktopIsThere = [&login] {
            if (const QByteArray line = login.line(); !line.isEmpty())
                qInfo("%s", line.constData());
            // startshelf put it there; one that stays tells the next login that this one failed. Only the session's own shell has the variable
            if (const QByteArray mark = qgetenv("SHELF_START_MARK"); !mark.isEmpty())
                QFile::remove(QFile::decodeName(mark));
            Startup::shown();   // not before: what waited keeps this thread busy for 0.1 s, and the wallpaper's frame needs it
            endSplash();
        };
        auto allDrawn = [pending, desktopIsThere, &guard, &login, session] {
            if (std::exchange(pending->over, true))
                return;
            login.mark("all drawn");
            Prewarm::release();
            if (session) {
                guard.shown();
                QTimer::singleShot(5000, qApp, &KWinWatch::settled);
            }
            // the wallpaper is decoded in the background: wait for it and for the frame that shows it, 400 ms at most
            auto *poll = new QTimer(qApp);
            poll->setInterval(5);
            QObject::connect(poll, &QTimer::timeout, qApp, [poll, desktopIsThere, ticks = 0]() mutable {
                QList<QQuickWindow *> desktops;
                bool ready = true;
                for (QWindow *w : QGuiApplication::topLevelWindows())
                    if (auto *d = qobject_cast<QQuickWindow *>(w); d && d->title() == u"shelf-desktop"_s) {
                        desktops << d;
                        ready &= d->property("wallpaperReady").toBool();
                    }
                if (!ready && ++ticks < 80)
                    return;
                poll->deleteLater();
                poll->stop();
                auto left = std::make_shared<int>(std::max<int>(1, desktops.size()));
                for (QQuickWindow *d : std::as_const(desktops)) {
                    QObject::connect(d, &QQuickWindow::frameSwapped, qApp, [desktopIsThere, left] {
                        if (*left > 0 && --*left == 0)
                            desktopIsThere();
                    }, Qt::SingleShotConnection);
                    d->update();
                }
                // a display that draws nothing (off, or just unplugged) doesn't hold it up
                QTimer::singleShot(100, qApp, [desktopIsThere, left] {
                    if (std::exchange(*left, 0) > 0)
                        desktopIsThere();
                });
            });
            poll->start();
        };
        for (QWindow *w : QGuiApplication::topLevelWindows()) {
            auto *qw = qobject_cast<QQuickWindow *>(w);
            if (!qw || !pending->kinds.contains(qw->title()))
                continue;
            if (qw->title() == u"shelf-menubar"_s && !qw->isVisible()) {   // it hides: nothing to wait for
                pending->kinds.remove(qw->title());
                continue;
            }
            ++pending->windows;
            QObject::connect(qw, &QQuickWindow::frameSwapped, &app, [title = qw->title(), pending, allDrawn, &login] {
                if (pending->kinds.size() == 3)
                    login.mark("first frame");
                pending->kinds.remove(title);
                if (--pending->windows == 0)
                    allDrawn();
                else if (pending->kinds.isEmpty())   // one display has everything: another one that is off must not hold it up
                    QTimer::singleShot(150, qApp, allDrawn);
            }, Qt::SingleShotConnection);
        }
    }

    auto *state = engine.singletonInstance<ShellState *>(u"ShelfShell"_s, u"ShellState"_s);
    if (!state)
        return leave(1);
    if (auto *notes = engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s)) {
        QObject::connect(notes, &NotificationsModel::soundRequested, state, &ShellState::playSound);
        QObject::connect(notes, &NotificationsModel::jarvisWanted, state, [state](const QString &what) {
            state->setNotificationCenterOpen(false);
            Launch::detached(u"shelf-jarvis"_s, what == u"app" ? QStringList{} : QStringList{u"--event"_s, what.section(u':', 1)});
        });
        QObject::connect(notes, &NotificationsModel::phoneWanted, state, [state](const QString &what) {
            state->setNotificationCenterOpen(false);
            if (what.startsWith(u"page:"))
                QDesktopServices::openUrl(QUrl(what.sliced(5), QUrl::StrictMode));
            else if (what == u"downloads")
                Launch::detached(u"shelf-finder"_s, {QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString()});
            else
                Launch::detached(u"shelf-phone"_s, what == u"messages" ? QStringList{u"--messages"_s} : QStringList{});
        });
        // Settings > Notifications: record each app that notifies, and apply its per-app options
        auto *settings = ShellSettings::create(nullptr, nullptr);
        notes->setPolicy([settings](const QString &key, const QString &name, const QString &icon) {
            settings->noteNotificationApp(key, name, icon);
            return settings->notificationPolicy(key);
        });
        // an app that only counts on its Dock icon is listed there too
        auto *apps = engine.singletonInstance<AppsModel *>(u"ShelfShell"_s, u"AppsModel"_s);
        if (auto *badges = engine.singletonInstance<LauncherEntries *>(u"ShelfShell"_s, u"LauncherEntries"_s))
            QObject::connect(badges, &LauncherEntries::badgeShown, settings, [settings, apps](const QString &id) {
                const QVariantMap app = apps ? apps->get(id) : QVariantMap();
                if (!app.isEmpty())
                    settings->noteNotificationApp(id, app.value(u"name"_s).toString(), app.value(u"icon"_s).toString());
            });
        if (!p.isSet(grab)) {
            auto *share = new ScreenShare(&app);
            QObject::connect(share, &ScreenShare::activeChanged, notes, &NotificationsModel::setBannersHidden);
            const auto follow = [share, settings] { share->setWatching(!settings->notificationsWhenSharing()); };
            QObject::connect(settings, &ShellSettings::changed, share, follow);
            Startup::later(share, "screen sharing", follow);
        }
    }
    QPointer<LockFeed> lockFeed;
    // Lock screen: Now Playing and what arrives while the screen is locked (lockfeed.h; the greeter reads a file)
    if (!p.isSet(grab)) {
        auto *settings = ShellSettings::create(nullptr, nullptr);
        auto *apps = engine.singletonInstance<AppsModel *>(u"ShelfShell"_s, u"AppsModel"_s);
        auto icon = [&engine, apps](const QString &appIcon) -> QImage {
            const QString name = apps ? apps->senderIcon(appIcon, {}) : QString();
            auto *provider = static_cast<QQuickImageProvider *>(engine.imageProvider(u"appicon"_s));
            return provider ? provider->requestImage(name.isEmpty() ? appIcon : name, nullptr, QSize(96, 96)) : QImage();
        };
        auto prefs = [settings, state] {
            return QVariantMap{{u"dark"_s, state->dark()}, {u"show"_s, settings->notificationsWhenLocked()}, {u"previews"_s, settings->notificationPreviews()}};
        };
        auto *feed = new LockFeed(engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s),
                                  engine.singletonInstance<NowPlaying *>(u"ShelfShell"_s, u"Media"_s), prefs, icon,
                                  LockFeed::defaultDir(), &app);
        feed->setUserSwitch(UserSwitch::instance());
        QObject::connect(UserSwitch::instance(), &UserSwitch::failed, &app, [](const QString &problem) {
            Alerts::instance()->message(UserSwitch::tr("Shelf couldn\u2019t switch users."), problem, u"system-settings"_s);
        });
        feed->watchScreenSaver();
        lockFeed = feed;
        auto *link = MusicLink::create(nullptr, nullptr);
        auto *songs = new SongBanner(engine.singletonInstance<NowPlaying *>(u"ShelfShell"_s, u"Media"_s),
                                     engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s),
                                     [settings, link, lockFeed] {
            const auto *windows = WindowTracker::instance();
            const bool inFront = windows && windows->activeMenuKind() == u"music" && !windows->frontWindow().isEmpty();
            return settings->songBanners() && !inFront && !link->mini() && !(lockFeed && lockFeed->locked());
        }, &app);
        QObject::connect(songs, &SongBanner::openRequested, link, &MusicLink::showRequested);
        // Another service becomes Music. The old one's web player ends, because it is nothing without being Music; Spotify stays
        // open, as the app it is.
        QObject::connect(settings, &ShellSettings::changed, link, [settings, link, apps, media = engine.singletonInstance<NowPlaying *>(u"ShelfShell"_s, u"Media"_s)] {
            const QString before = MusicService::chosen(), now = settings->musicService();
            if (now == before)
                return;
            if (auto *windows = WindowTracker::instance(); windows && before != u"spotify")
                for (const QString &id : windows->runningAppIds())
                    if (MusicService::isMusicWindow(id))
                        windows->closeApp(id);
            MusicService::chosen() = now;
            apps->reload();
            media->serviceChanged();
            link->setPaths(MusicLink::defaultPaths());
        });
    }
    // Settings > Notifications > when display is sleeping (displaywake.h)
    if (auto *notes = engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s); notes && !p.isSet(grab)) {
        auto *settings = ShellSettings::create(nullptr, nullptr);
        auto *wake = new DisplayWake([settings, lockFeed] {
            return settings->notificationsWhenAsleep() && (!(lockFeed && lockFeed->locked()) || settings->notificationsWhenLocked());
        }, &app);
        auto *display = new DisplayLink(wake);
        QObject::connect(display, &DisplayLink::asleepChanged, wake, &DisplayWake::setAsleep);
        QObject::connect(display, &DisplayLink::used, wake, &DisplayWake::setUsed);
        QObject::connect(wake, &DisplayWake::light, display, &DisplayLink::light);
        QObject::connect(wake, &DisplayWake::dark, display, &DisplayLink::dark);
        QObject::connect(notes, &NotificationsModel::arrived, wake, &DisplayWake::arrived);
        QObject::connect(wake, &DisplayWake::lateBanner, notes, [notes](uint id) {
            QTimer::singleShot(0, notes, [notes, id] { notes->pauseTimeout(id, true); });   // its timer starts after this signal
            QTimer::singleShot(DisplayWake::kHoldMs, notes, [notes, id] { notes->pauseTimeout(id, false); });
        });
    }
    // Settings > Accessibility: VoiceOver and Read & Speak (speech.h), Hover Text (hovertext.h)
    if (!p.isSet(grab)) {
        auto *settings = ShellSettings::create(nullptr, nullptr);
        auto *speech = new Speech(&ClipboardHistory::selectedText, &app);
        const auto pane = [](const QString &id) { Launch::detached(u"shelf-settings"_s, {u"--pane"_s, id}); };
        QObject::connect(speech, &Speech::missing, settings, [settings, pane](const QString &what) {
            const bool reader = what == u"orca";
            if (reader)
                settings->setVoiceOver(false);
            pane(reader ? u"accessibility/voiceover"_s : u"accessibility/speak"_s);   // it says what is missing and installs it
        });
        QObject::connect(speech, &Speech::gaveUp, settings, [settings] {
            settings->setVoiceOver(false);
            Alerts::instance()->message(QCoreApplication::translate("Speech", "VoiceOver couldn\u2019t be started."),
                                        QCoreApplication::translate("Speech", "Orca, the screen reader, quit at once. In Terminal, orca says why."), u"org.shelf.settings"_s);
        });
        QObject::connect(state, &ShellState::voiceOverKey, settings, [settings] { settings->setVoiceOver(!settings->voiceOver()); });
        QObject::connect(state, &ShellState::speakKey, speech, [settings, speech] { speech->speakSelection(settings->speechRate()); });
        const auto follow = [settings, speech, state, reader = false]() mutable {
            if (settings->voiceOver() != reader) {
                reader = settings->voiceOver();
                if (reader)
                    Accessibles::publish(u"IsEnabled"_s, true);
                Accessibles::publish(u"ScreenReaderEnabled"_s, reader);
                speech->setReader(reader);
            }
            state->setSpeakKey(settings->speakSelection());
            HoverText::create(nullptr, nullptr)->setOn(settings->hoverText());
        };
        auto *follower = new QObject(&app);
        QObject::connect(settings, &ShellSettings::changed, follower, follow);
        Startup::later(follower, "accessibility", [settings] { Q_EMIT settings->changed(); });
    }
    // Disk almost full, low battery, something new that starts by itself (systemnotices.h): after the first frames
    if (auto *notes = engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s); notes && !p.isSet(grab)) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/shelf/"_s;
        auto *notices = new SystemNotices(notes, &app);
        QObject::connect(notices, &SystemNotices::openPane, &app, [](const QString &pane) { Launch::detached(u"shelf-settings"_s, {u"--pane"_s, pane}); });
        auto *diskWatch = new DiskWatch(dir + u"notices.conf"_s, &DiskWatch::disks, notices);
        QObject::connect(diskWatch, &DiskWatch::almostFull, notices, &SystemNotices::diskAlmostFull);
        QObject::connect(diskWatch, &DiskWatch::fine, notices, &SystemNotices::diskFine);
        auto *background = new BackgroundWatch(BackgroundItems::Dirs::standard(), dir + u"background-items.json"_s, notices);
        QObject::connect(background, &BackgroundWatch::added, notices, &SystemNotices::backgroundItems);
        Startup::later(notices, "system notices", [notices, background, disk = diskWatch] {
            background->start();
            disk->look();
            auto *battery = new BatteryWatch(QDBusConnection::systemBus(), notices);
            QObject::connect(battery, &BatteryWatch::low, notices, &SystemNotices::lowBattery);
            QObject::connect(battery, &BatteryWatch::fine, notices, &SystemNotices::batteryFine);
        });
    }
    // The phone (docs/phone.md): its battery in the widget, and the shared clipboard while that is on
    if (!p.isSet(grab)) {
        auto *phone = new PhoneState(&app);
        new PhoneClipboard(phone, phone);
        QObject::connect(phone, &PhoneState::changed, phone, [phone] { BatteryDevices::create(nullptr, nullptr)->setPhone(phone->battery()); });
    }
    // Back from sleep: timers stood still meanwhile (wakewatch.h)
    if (!p.isSet(grab)) {
        auto *wake = new WakeWatch(QDBusConnection::systemBus(), &app);
        auto *warm = new NightUntil::Watch(&app);
        QObject::connect(wake, &WakeWatch::woke, warm, &NightUntil::Watch::check);
        QObject::connect(wake, &WakeWatch::woke, &app, [&engine, lockFeed] {
            if (lockFeed)
                lockFeed->clockJumped();
            ShellSettings::create(nullptr, nullptr)->checkSchedules();
            ClipboardHistory::create(nullptr, nullptr)->expire(QDateTime::currentDateTime());
            if (auto *status = engine.singletonInstance<SystemStatus *>(u"ShelfShell"_s, u"SystemStatus"_s))
                status->woke();
            // the network needs a moment longer; a forecast that fails is tried again by itself
            QTimer::singleShot(8000, qApp, [] {
                if (auto *w = WeatherService::running())
                    w->schedule();
            });
            // a sleep that was refused looks like nothing but a short dark screen: say what happened
            auto *notes = engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s);
            auto *state = engine.singletonInstance<ShellState *>(u"ShelfShell"_s, u"ShellState"_s);
            QTimer::singleShot(3000, state, [state, notes] {
                state->askAboutSleep(10000, [notes](const QByteArray &json) {
                    if (const QString why = SleepReport::refusal(json); !why.isEmpty())
                        notes->notify(QCoreApplication::translate("SleepReport", "System Settings"), 0, u"org.shelf.settings"_s,
                                      QCoreApplication::translate("SleepReport", "The computer didn’t go to sleep"), why, {},
                                      {{u"desktop-entry"_s, u"org.shelf.settings"_s}}, -1);
                });
            });
        });
        // The clock was hours off at login and has been put right (or it was set by hand)
        auto *clock = new ClockWatch(&app);
        QObject::connect(clock, &ClockWatch::jumped, &app, [&engine](qint64 ms) {
            qInfo("the clock was set by %lld s", ms / 1000);
            if (auto *notes = engine.singletonInstance<NotificationsModel *>(u"ShelfShell"_s, u"NotificationsModel"_s))
                notes->clockJumped(ms);
            ClipboardHistory::create(nullptr, nullptr)->clockJumped(ms);
            if (auto *recent = engine.singletonInstance<RecentItems *>(u"ShelfShell"_s, u"RecentItems"_s))
                recent->clockJumped(ms);
            ShellSettings::create(nullptr, nullptr)->checkSchedules();
            if (auto *w = WeatherService::running())
                w->clockJumped();
        });
    }
    // Apple menu > Recent Items: every app Shelf launches (Dock, Spotlight, Apps, menus) joins the history
    if (auto *apps = engine.singletonInstance<AppsModel *>(u"ShelfShell"_s, u"AppsModel"_s)) {
        auto *recent = engine.singletonInstance<RecentItems *>(u"ShelfShell"_s, u"RecentItems"_s);
        if (recent)
            QObject::connect(apps, &AppsModel::launched, recent, &RecentItems::noteApp);
    }
    // Settings > Sound > "Play sound on startup": once per login session, so a shell restart doesn't replay it
    {
        const QString marker = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u"/shelf-startup-sound"_s;
        if (!QFile::exists(marker)) {
            QFile f(marker);
            if (f.open(QIODevice::WriteOnly))
                state->playSound(u"login"_s);
        }
    }
    if (p.isSet(dark))
        state->setDark(true);
    if (p.isSet(light))
        state->setDark(false);
    if (p.isSet(open))
        QTimer::singleShot(300, state, [eng = &engine, what = p.value(open)] { openSurface(eng, what); });
    QDBusConnection::sessionBus().registerObject(u"/Weather"_s, new WeatherLink(nullptr, &app), QDBusConnection::ExportScriptableSlots);
    // tools/dev/shell-perf.sh drives every surface and reads the heap through this; a session never sets the variable
    if (qEnvironmentVariableIntValue("SHELF_DEV_INPUT") == 1)
        QDBusConnection::sessionBus().registerObject(u"/Dev"_s, new DevControl(&engine, &app), QDBusConnection::ExportScriptableSlots);

    if (p.isSet(grab)) {
        const QString dir = p.value(grab);
        QDir().mkpath(dir);
        QTimer::singleShot(1500, &app, [dir] {
            int i = 0, saved = 0;
            for (QWindow *w : QGuiApplication::topLevelWindows()) {
                auto *qw = qobject_cast<QQuickWindow *>(w);
                if (!qw || !qw->isVisible())
                    continue;
                const QString file = QStringLiteral("%1/%2-%3.png").arg(dir, qw->title()).arg(i++);
                if (qw->grabWindow().save(file)) {
                    qInfo("grabbed %s (%dx%d)", qPrintable(file), qw->width(), qw->height());
                    ++saved;
                }
            }
            QCoreApplication::exit(saved ? 0 : 3);
        });
    }
    if (Startup::traced())
        qInfo("startup: event loop %lld ms", startup.elapsed());
    static int code;
    code = app.exec();
    if (!p.isSet(windowed) && !p.isSet(grab)) {
        const bool saved = letGo();
        if (session)
            guard.shown();
        if (!saved)
            _exit(code);   // the thread is in the middle of writing: nothing may be torn down under it
        // Taking everything down can hang (a compositor or a driver that doesn't answer), and nobody waits for this process any
        // more: it would stay behind for good, with all its memory.
        std::signal(SIGALRM, [](int) { _exit(code); });
        alarm(5);
    }
    return leave(code);
}

#include "main.moc"
