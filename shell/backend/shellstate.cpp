#include "inifile.h"
#include "portalsettings.h"
#include "soundplayer.h"
#include "inputsources.h"
#include "shellstate.h"
#include "hardware.h"
#include "musiclink.h"
#include "desktopfiles.h"
#include "launch.h"
#include "lockfeed.h"
#include <QDBusAbstractAdaptor>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDBusMessage>
#include <QFileInfo>

#include <KConfig>
#include <KConfigGroup>
#include <KGlobalAccel>
#include <KGlobalShortcutInfo>

#include <pwd.h>
#include <unistd.h>

#include <QAction>
#include <QSaveFile>
#include <QElapsedTimer>
#include <QThreadPool>
#include <QTimer>
#include <QGuiApplication>
#include <QColor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDir>
#include <QFileSystemWatcher>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QSettings>
#include <QCryptographicHash>
#include <QStandardPaths>

#include "apps.h"
#include "controldetails.h"
#include "settings.h"
#include "windows.h"
#include "gesturesettle.h"
#include "assetpaths.h"
#include "uifont.h"
#include "brightness.h"
#include "keychord.h"
#include "keysender.h"
#include "sleepreport.h"
#include "startup.h"
#include "userswitch.h"
#include "shelf_tokens.h"

static bool s_demo = false;

namespace
{
// org.kde.LogoutPrompt (M4 "no KDE UI"): the power button (powerdevil's "show logout screen"), Ctrl+Alt+Del
// (plasma_session_shortcuts) and Plasma's SessionManagement ask this name for a logout screen. D-Bus would start
// KDE's ksmserver-logout-greeter for it; in Shelf the shell owns the name and shows its own SessionDialog.
class LogoutPromptAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.LogoutPrompt")
public:
    LogoutPromptAdaptor(QObject *holder, ShellState *state)
        : QDBusAbstractAdaptor(holder)
        , m_state(state)
    {
    }
public Q_SLOTS:
    void promptLogout() { m_state->sessionAction(QStringLiteral("logout")); }
    void promptShutDown() { m_state->sessionAction(QStringLiteral("shutdown")); }
    void promptReboot() { m_state->sessionAction(QStringLiteral("restart")); }
    void promptAll() { m_state->sessionAction(QStringLiteral("shutdown")); }   // macOS's power-key alert

private:
    ShellState *m_state;
};
} // namespace

// The MiniPlayer has the keyboard: Cmd+Q, Cmd+H and Cmd+M must not reach the window that was in front before
static bool miniPlayerActive()
{
    const auto *link = MusicLink::create(nullptr, nullptr);
    return link->mini() && link->miniActive;
}

static bool musicInFront()
{
    const auto *t = WindowTracker::create(nullptr, nullptr);
    return miniPlayerActive() || (!t->desktopFocused() && t->activeMenuKind() == u"music");
}

ShellState::ShellState(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    // Global shortcuts belong to the ONE shell that owns org.shelf.Shell. kglobalaccel keys actions by component
    // ("shelf-shell"), not by process: a second shelf-shell on the same bus (CTest's shell-qml-smoke, --grab runs)
    // re-registered them and, when it quit, its QActions marked the whole component inactive, so the live shell's
    // Cmd+Space/Cmd+Tab/Cmd+H silently stopped working until it was restarted. A shell that finds the name taken
    // waits for it to be released (the previous instance exiting during a swap) and takes over then.
    // replaceable, as main() asked for it (asking again would take that back)
    const auto claim = bus.isConnected() && bus.interface()
        ? bus.interface()->registerService(QStringLiteral("org.shelf.Shell"), QDBusConnectionInterface::DontQueueService, QDBusConnectionInterface::AllowReplacement)
        : QDBusReply<QDBusConnectionInterface::RegisterServiceReply>(QDBusError(QDBusError::Disconnected, QString()));
    const bool owner = claim.isValid() && claim.value() == QDBusConnectionInterface::ServiceRegistered;
    if (owner)
        bus.registerObject(QStringLiteral("/Shell"), this, QDBusConnection::ExportScriptableSlots);
    else if (!s_demo) {
        qWarning("org.shelf.Shell already taken; is another shelf-shell running? Waiting for it to quit.");
        auto *watcher = new QDBusServiceWatcher(QStringLiteral("org.shelf.Shell"), bus,
                                                QDBusServiceWatcher::WatchForUnregistration, this);
        connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this, watcher] {
            auto b = QDBusConnection::sessionBus();
            if (!b.registerService(QStringLiteral("org.shelf.Shell")))
                return;
            watcher->deleteLater();
            b.registerObject(QStringLiteral("/Shell"), this, QDBusConnection::ExportScriptableSlots);
            registerShortcuts();
        });
    }
    {
        auto *prompt = new QObject(this);   // its own object: /Shell exports scriptable slots only
        new LogoutPromptAdaptor(prompt, this);
        if (bus.registerObject(QStringLiteral("/LogoutPrompt"), prompt, QDBusConnection::ExportAdaptors))
            bus.registerService(QStringLiteral("org.kde.LogoutPrompt"));
    }
    // KGlobalAccel talks to kglobalaccel synchronously over D-Bus; when the daemon has to be activated (or can't
    // be) each call can block for seconds. Register after the first frames are up so the shell never starts blank.
    Startup::later(this, "shortcuts", [this, owner] {
        if (!owner)   // a second shell (tests, --grab) never touches the live session's shortcuts
            return;
        QElapsedTimer t;
        t.start();
        registerShortcuts();
        if (t.elapsed() > 200)
            qWarning("global shortcut registration took %lld ms (is kglobalaccel running?)", t.elapsed());
    });
    if (owner && !PortalSettings::publish(this, bus))
        qWarning("GTK 4 apps can't ask for the side of their window buttons");
    if (FileSaver::running())   // the session's shell, not a test or --grab
        Startup::later(this, "sounds", [this] {
            prepareSounds();
            auto *s = ShellSettings::create(nullptr, nullptr);
            connect(s, &ShellSettings::changed, this, [this, s, last = QStringList{s->alertSound(), s->soundEffectsDevice()}]() mutable {
                if (const QStringList now{s->alertSound(), s->soundEffectsDevice()}; now != std::exchange(last, now))
                    prepareSounds();
            });
        });
    if (FileSaver::running())   // Settings > Appearance > Font for the other apps; at the start only when there is something to put right
        Startup::later(this, "font", [this] {
            const auto share = [] {
                if (!qEnvironmentVariableIsSet("SHELF_NO_SYSTEM_APPEARANCE"))
                    Launch::detached(QStringLiteral("shelf-app-theme"), {QStringLiteral("font")});
            };
            const auto *f = ShelfKit::UiFont::instance();
            connect(f, &ShelfKit::UiFont::changed, this, share);
            if (!f->family().isEmpty() || !f->fixed().isEmpty() || QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf/app-font.json")))
                share();
        });
    // Dark is Shelf's default appearance; the choice persists in shell.conf [Appearance] mode.
    // System Settings (another process) edits the same file: ShellSettings re-reads it on change, and an
    // "auto" appearance flips at its own times.
    auto *settings = ShellSettings::create(nullptr, nullptr);
    m_dark = settings->darkNow();
    connect(settings, &ShellSettings::changed, this, [this, settings] {
        if (settings->darkNow() == m_dark)
            return;
        m_dark = settings->darkNow();
        applySystemAppearance();
        Q_EMIT darkChanged();
    });
    QTimer::singleShot(0, this, &ShellState::watchTrash);
    QTimer::singleShot(0, this, &ShellState::watchGlass);
    Startup::later(this, "system appearance", [this] { applySystemAppearance(); });
}

// Apps follow the shell: Qt/KDE apps through the Shelf colour scheme (which also drives the XDG portal's
// color-scheme for Flatpaks/Electron/Firefox), GTK through gsettings. Fire-and-forget; missing tools are fine.
void ShellState::applySystemAppearance()
{
    if (qEnvironmentVariableIsSet("SHELF_NO_SYSTEM_APPEARANCE"))
        return;
    Launch::detached(QStringLiteral("plasma-apply-colorscheme"),
                            {m_dark ? QStringLiteral("ShelfDark") : QStringLiteral("ShelfLight")});
    Launch::detached(QStringLiteral("gsettings"),
                            {QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("color-scheme"),
                             m_dark ? QStringLiteral("prefer-dark") : QStringLiteral("default")});
    // Settings > Appearance > Other Apps (off unless turned on there): the GTK and Kvantum themes follow
    if (QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf/app-theme.json")))
        Launch::detached(QStringLiteral("shelf-app-theme"), {QStringLiteral("sync"), m_dark ? QStringLiteral("dark") : QStringLiteral("light")});
}

void ShellState::setDemoMode(bool on) { s_demo = on; }
bool ShellState::demo() const { return s_demo; }

QString ShellState::userName() const
{
    if (const passwd *pw = getpwuid(getuid())) {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos).section(u',', 0, 0).trimmed();
        return gecos.isEmpty() ? QString::fromLocal8Bit(pw->pw_name) : gecos;
    }
    return qEnvironmentVariable("USER");
}

// Opt+Esc belongs to the apps while nobody wants it
void ShellState::setSpeakKey(bool on)
{
    if (on == m_speakKeyOn)
        return;
    m_speakKeyOn = on;
    if (!m_speakKey)
        return;   // registerShortcuts() does it
    if (on) {
        KGlobalAccel::self()->setDefaultShortcut(m_speakKey, {QKeySequence(Qt::ALT | Qt::Key_Escape)});
        KGlobalAccel::self()->setShortcut(m_speakKey, {QKeySequence(Qt::ALT | Qt::Key_Escape)});
    } else {
        KGlobalAccel::self()->removeAllShortcuts(m_speakKey);
    }
}

void ShellState::registerShortcuts()
{
    // Cmd is physical Alt remapped to Meta by keyd (IDEA.md 5.10), so Cmd+Space arrives as Meta+Space.
    // `typed`: the key as KWin reports it when Shift changes the symbol. KWin drops a Shift that the layout consumed for
    // anything but letters, so Cmd+Shift+3 arrives as Meta+# (US; £ UK, § German) and never matched "Meta+Shift+3".
    struct S { const char *name; const char *text; QKeySequence key; std::function<void()> fn; QList<QKeySequence> typed = {}; };
    const QList<S> list = {
        {"spotlight", "Spotlight (Search or Ask)", QKeySequence(Qt::META | Qt::Key_Space), [this] { ToggleSpotlight(); }},
        {"control-center", "Control Center", QKeySequence(), [this] { ToggleControlCenter(); }},
        {"notification-center", "Notification Center", QKeySequence(), [this] { ToggleNotificationCenter(); }},
        {"apps", "Apps", QKeySequence(Qt::Key_LaunchB), [this] { ToggleApps(); }},   // Launchpad key; F4 per spec is opt-in (steals F4 from apps)
        {"lock-screen", "Lock Screen", QKeySequence(Qt::META | Qt::CTRL | Qt::Key_Q), [this] { sessionAction(QStringLiteral("lock")); }},
        {"log-out", "Log Out", QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_Q), [this] { sessionAction(QStringLiteral("logout")); }},
        {"screenshot-screen", "Save picture of screen", QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_3), [this] { Q_EMIT screenshotRequested(3); },
            {QKeySequence(Qt::META | Qt::Key_NumberSign), QKeySequence(Qt::META | Qt::Key_sterling), QKeySequence(Qt::META | Qt::Key_section)}},
        {"screenshot-area", "Save picture of selected area", QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_4), [this] { Q_EMIT screenshotRequested(4); }, {QKeySequence(Qt::META | Qt::Key_Dollar)}},
        {"screenshot-print", "Screenshot (Print key)", QKeySequence(Qt::Key_Print), [this] { Q_EMIT screenshotRequested(3); }},
        {"switcher-next", "Application Switcher", QKeySequence(Qt::META | Qt::Key_Tab), [this] { SwitcherNext(); }},
        {"switcher-prev", "Application Switcher (reverse)", QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_Backtab), [this] { SwitcherPrev(); }},
        // 5.3: Cmd+` walks the front app's windows; Cmd+H hides it; Opt+Cmd+H hides every other app
        {"cycle-windows", "Move focus to next window", QKeySequence(Qt::META | Qt::Key_QuoteLeft), [] { WindowTracker::create(nullptr, nullptr)->cycleAppWindows(false); }},
        {"cycle-windows-reverse", "Move focus to previous window", QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_AsciiTilde), [] { WindowTracker::create(nullptr, nullptr)->cycleAppWindows(true); },
            {QKeySequence(Qt::META | Qt::Key_AsciiTilde)}},
        {"hide-app", "Hide the front app", QKeySequence(Qt::META | Qt::Key_H), [this] {
             if (m_switcher) { Q_EMIT switcherAppKey(QStringLiteral("h")); return; }   // Cmd+Tab, then H: that app
             if (miniPlayerActive()) return;
             auto *t = WindowTracker::create(nullptr, nullptr);
             t->hideApp(t->activeAppId());
         }},
        // macOS Cmd+Q / Cmd+M work in every app, not only in apps that know Meta chords (keyd sends Meta+Q/M:
        // Zen, Electron and GTK apps ignored them). Finder has no Quit (macOS).
        {"quit-app", "Quit the front app", QKeySequence(Qt::META | Qt::Key_Q), [this] {
             if (m_switcher) { Q_EMIT switcherAppKey(QStringLiteral("q")); return; }
             if (miniPlayerActive()) { Q_EMIT MusicLink::create(nullptr, nullptr)->quitRequested(); return; }
             auto *t = WindowTracker::create(nullptr, nullptr);
             if (!t->desktopFocused() && !t->activeAppId().isEmpty() && t->activeAppId() != u"org.shelf.finder")
                 t->closeApp(t->activeAppId());
         }},
        {"minimize-window", "Minimize the front window", QKeySequence(Qt::META | Qt::Key_M), [] {
             auto *t = WindowTracker::create(nullptr, nullptr);
             if (!t->desktopFocused() && !miniPlayerActive())
                 t->minimizeActive();
         }},
        // Close All and Minimize All (macOS: Option with Cmd+W and Cmd+M), the same as Option in the menus. Ctrl+Alt+W is what a
        // keyd layout without its [cmd+opt] w line makes of the physical keys
        {"close-all", "Close all windows of the front app", QKeySequence(Qt::META | Qt::ALT | Qt::Key_W), [] {
             if (miniPlayerActive()) { Q_EMIT MusicLink::create(nullptr, nullptr)->showRequested(); return; }   // as Cmd+W there
             if (musicInFront()) { MusicLink::create(nullptr, nullptr)->requestClose(); return; }   // it plays on
             WindowTracker::create(nullptr, nullptr)->closeAllOfActive();
         }, {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_W)}},
        {"minimize-all", "Minimize all windows of the front app", QKeySequence(Qt::META | Qt::ALT | Qt::Key_M), [] {
             if (musicInFront()) { Q_EMIT MusicLink::create(nullptr, nullptr)->miniRequested(); return; }   // its own Opt+Cmd+M
             WindowTracker::create(nullptr, nullptr)->minimizeAllOfActive();
         }},
        {"force-quit", "Force Quit Applications", QKeySequence(Qt::META | Qt::ALT | Qt::Key_Escape), [this] { Q_EMIT forceQuitRequested(); }},
        {"screenshot-toolbar", "Screenshot and recording options", QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_5), [this] {
             Q_EMIT launchRequested(QStringLiteral("org.shelf.screenshot"));
         }, {QKeySequence(Qt::META | Qt::Key_Percent)}},
        {"hide-others", "Hide Others", QKeySequence(Qt::META | Qt::ALT | Qt::Key_H), [] { WindowTracker::create(nullptr, nullptr)->hideOthers(); }},
        // Tiling (IDEA.md 5.3): PC keyboards have no Globe key, so Ctrl+Opt+arrows; two in a row make a quarter. KWin's own
        // Meta+arrows can't be typed (keyd sends Cmd+arrows as Home/End).
        {"tile-left", "Tile window to the left", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Left), [this] { kwinShortcut(QStringLiteral("Window Quick Tile Left")); }},
        {"tile-right", "Tile window to the right", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Right), [this] { kwinShortcut(QStringLiteral("Window Quick Tile Right")); }},
        {"tile-top", "Tile window to the top", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Up), [this] { kwinShortcut(QStringLiteral("Window Quick Tile Top")); }},
        {"tile-bottom", "Tile window to the bottom", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Down), [this] { kwinShortcut(QStringLiteral("Window Quick Tile Bottom")); }},
        {"tile-fill", "Fill the screen with the window", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Return), [this] { kwinShortcut(QStringLiteral("Window Maximize")); }},
        {"menu-bar", "Move focus to the menu bar", QKeySequence(Qt::CTRL | Qt::Key_F2), [this] { FocusMenuBar(); }},
        {"dock", "Move focus to the Dock", QKeySequence(Qt::CTRL | Qt::Key_F3), [this] { FocusDock(); }},
        {"volume-up", "Volume Up", QKeySequence(Qt::Key_VolumeUp), [this] { Q_EMIT mediaKey(QStringLiteral("volume-up")); }},
        {"volume-down", "Volume Down", QKeySequence(Qt::Key_VolumeDown), [this] { Q_EMIT mediaKey(QStringLiteral("volume-down")); }},
        {"volume-mute", "Mute", QKeySequence(Qt::Key_VolumeMute), [this] { Q_EMIT mediaKey(QStringLiteral("volume-mute")); }},
        {"brightness-up", "Brightness Up", QKeySequence(Qt::Key_MonBrightnessUp), [this] { Q_EMIT mediaKey(QStringLiteral("brightness-up")); }},
        {"brightness-down", "Brightness Down", QKeySequence(Qt::Key_MonBrightnessDown), [this] { Q_EMIT mediaKey(QStringLiteral("brightness-down")); }},
        // macOS Opt+Cmd+D: Option is Alt, Cmd is Meta (keyd)
        // Jarvis (IDEA.md 7.2/7.3): Opt+Space = push-to-talk while held, toggle on tap (press/release below);
        // Opt+Cmd+J = Write with Jarvis on the selected text
        {"jarvis-voice", "Talk to Jarvis (hold or tap)", QKeySequence(Qt::ALT | Qt::Key_Space), [] {}},
        {"jarvis-write", "Write with Jarvis", QKeySequence(Qt::META | Qt::ALT | Qt::Key_J), [this] { Q_EMIT writeRequested({}, {}, {}); }},
        {"voiceover", "Turn VoiceOver on or off", QKeySequence(Qt::META | Qt::Key_F5), [this] { Q_EMIT voiceOverKey(); }},
        {"emoji", "Emoji & Symbols", QKeySequence(Qt::META | Qt::CTRL | Qt::Key_Space), [this] { Q_EMIT emojiRequested(); }},
        {"dock-autohide", "Turn Dock Hiding On/Off", QKeySequence(Qt::META | Qt::ALT | Qt::Key_D), [] {
             auto *s = ShellSettings::create(nullptr, nullptr);
             s->setDockAutohide(!s->dockAutohide());
         }},
        // the same physical keys through a keyd layout older than its [cmd+opt] section (/etc/keyd/shelf.conf is a copy
        // that package updates don't touch): Cmd+D is sent as Ctrl+D there, so Opt+Cmd+D arrives as Ctrl+Alt+D
        {"dock-autohide-ctrl", "Turn Dock Hiding On/Off (older keyboard layout)", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_D), [] {
             auto *s = ShellSettings::create(nullptr, nullptr);
             s->setDockAutohide(!s->dockAutohide());
         }},
    };
    // KWin's own task switcher ("Walk Through Windows", KDE's Alt+Tab screen) also binds Meta+Tab, Meta+Shift+Tab and
    // Meta+`/~ by default, and kglobalaccel hands a doubly bound key to KWin, so Cmd+Tab (physical Alt+Tab through
    // keyd) showed KDE's switcher. In a Shelf session take those keys off KWin's actions; KWin keeps Alt+Tab.
    // KWin's own task switcher ("Walk Through Windows", KDE's Alt+Tab screen) also binds Meta+Tab, Meta+Shift+Tab and
    // Meta+`/~ by default, and kglobalaccel hands a doubly bound key to KWin, so Cmd+Tab (physical Alt+Tab through
    // keyd) showed KDE's switcher. In a Shelf session take those keys off KWin (it keeps Alt+Tab).
    // stealShortcutSystemwide() clears the key from every owner, ours included, and a cleared key is then autoloaded
    // as "none", so these actions are re-bound to their defaults whenever their key is free.
    const QList<QKeySequence> switchKeys = {QKeySequence(Qt::META | Qt::Key_Tab), QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_Backtab),
                                            QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_Tab), QKeySequence(Qt::META | Qt::Key_QuoteLeft),
                                            QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_AsciiTilde), QKeySequence(Qt::META | Qt::Key_AsciiTilde),
                                            QKeySequence(Qt::CTRL | Qt::Key_F2),    // KWin: Switch to Desktop 2 (keeps Meta+F2)
                                            QKeySequence(Qt::CTRL | Qt::Key_F3),    // KWin: Switch to Desktop 3
                                            QKeySequence(Qt::META | Qt::CTRL | Qt::Key_A),   // KWin: Activate Window Demanding Attention; Finder: Make Alias
                                            QKeySequence(Qt::META | Qt::Key_F5),    // KWin: Center Pointer in Focused Window; VoiceOver
                                            QKeySequence(Qt::META | Qt::Key_D)};   // KWin: Peek at Desktop; Terminal: Split Pane Right
    const bool shelfSession = qEnvironmentVariableIntValue("SHELF_SESSION") == 1;
    if (shelfSession) {
        // KRunner doesn't run here (session/systemd), but its keys Alt+Space, Alt+F2 and Search still tried to start it: an alert
        // "Launching KRunner (Failed)" instead of Jarvis. For this session only: a Plasma session reads KRunner's own file again.
        for (const char *action : {"_launch", "RunClipboard"}) {
            QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                                                            QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("unregister"));
            m << QStringLiteral("org.kde.krunner.desktop") << QString::fromLatin1(action);
            QDBusConnection::sessionBus().send(m);
        }
        for (const QKeySequence &k : switchKeys) {
            const QList<KGlobalShortcutInfo> owners = KGlobalAccel::globalShortcutsByKey(k);
            for (const KGlobalShortcutInfo &o : owners)
                if (o.componentUniqueName() == u"kwin") {
                    KGlobalAccel::stealShortcutSystemwide(k);
                    break;
                }
        }
    }
    for (const auto &s : list) {
        auto *a = new QAction(QString::fromLatin1(s.text), this);
        a->setObjectName(QString::fromLatin1(s.name));
        a->setProperty("componentName", QStringLiteral("shelf-shell"));
        a->setProperty("componentDisplayName", QStringLiteral("Shelf"));
        const QList<QKeySequence> keys = QList<QKeySequence>{s.key} + s.typed;
        KGlobalAccel::self()->setDefaultShortcut(a, keys);
        KGlobalAccel::self()->setShortcut(a, keys);
        // saved by a version that only knew the unshifted form: add the rest (a key the user picked is kept)
        if (!s.typed.isEmpty() && KGlobalAccel::self()->shortcut(a) == QList<QKeySequence>{s.key})
            KGlobalAccel::self()->setShortcut(a, keys, KGlobalAccel::NoAutoloading);
        if (shelfSession && switchKeys.contains(s.key) && KGlobalAccel::self()->shortcut(a).isEmpty()
            && KGlobalAccel::globalShortcutsByKey(s.key).isEmpty())
            KGlobalAccel::self()->setShortcut(a, keys, KGlobalAccel::NoAutoloading);
        connect(a, &QAction::triggered, this, s.fn);
        if (qstrcmp(s.name, "jarvis-voice") == 0)
            m_voiceAction = a;
    }
    // The keyboard's player keys, under the name and actions Plasma's media applet uses (plasmashell doesn't run here).
    // The keys belong to that component already, so nobody has to give them up and nobody else gets them, and it is the
    // one kscreenlocker lets through while the screen is locked (KSldApp: "mediacontrol").
    const struct { const char *name; const char *text; Qt::Key key; const char *what; } playerKeys[] = {
        {"playpausemedia", "Play/Pause media playback", Qt::Key_MediaPlay, "media-playpause"},
        {"nextmedia", "Media playback next", Qt::Key_MediaNext, "media-next"},
        {"previousmedia", "Media playback previous", Qt::Key_MediaPrevious, "media-previous"},
        {"stopmedia", "Stop media playback", Qt::Key_MediaStop, "media-stop"},
        {"pausemedia", "Pause media playback", Qt::Key_MediaPause, "media-pause"},
    };
    for (const auto &k : playerKeys) {
        auto *a = new QAction(QString::fromLatin1(k.text), this);
        a->setObjectName(QString::fromLatin1(k.name));
        a->setProperty("componentName", QStringLiteral("mediacontrol"));
        a->setProperty("componentDisplayName", QStringLiteral("Media Controller"));
        KGlobalAccel::self()->setDefaultShortcut(a, {QKeySequence(k.key)});
        KGlobalAccel::self()->setShortcut(a, {QKeySequence(k.key)});
        connect(a, &QAction::triggered, this, [this, what = QString::fromLatin1(k.what)] { Q_EMIT mediaKey(what); });
    }
    // Input sources: Ctrl+Space goes back to the last one, Ctrl+Opt+Space on to the next. Editors use Ctrl+Space for completion, so
    // the keys are only taken while there is something to switch (as on macOS)
    {
        auto *input = InputSources::instance();
        const auto make = [this](const char *name, const QString &text) {
            auto *a = new QAction(text, this);
            a->setObjectName(QString::fromLatin1(name));
            a->setProperty("componentName", QStringLiteral("shelf-shell"));
            a->setProperty("componentDisplayName", QStringLiteral("Shelf"));
            return a;
        };
        QAction *back = make("input-previous", QStringLiteral("Select the previous input source"));
        QAction *next = make("input-next", QStringLiteral("Select next source in Input menu"));
        connect(back, &QAction::triggered, input, &InputSources::previous);
        connect(next, &QAction::triggered, input, [input] { input->step(1); });
        const auto follow = [input, back, next, on = false]() mutable {
            if (input->available() == on)
                return;
            on = input->available();
            const std::pair<QAction *, QKeySequence> keys[] = {{back, QKeySequence(Qt::CTRL | Qt::Key_Space)}, {next, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Space)}};
            for (const auto &[a, key] : keys) {
                if (on) {
                    KGlobalAccel::self()->setDefaultShortcut(a, {key});
                    KGlobalAccel::self()->setShortcut(a, {key});
                } else {
                    KGlobalAccel::self()->removeAllShortcuts(a);
                }
            }
        };
        connect(input, &InputSources::changed, this, follow);
        QTimer::singleShot(0, input, [input] { Q_EMIT input->changed(); });
    }
    m_speakKey = new QAction(QStringLiteral("Speak selection"), this);
    m_speakKey->setObjectName(QStringLiteral("speak-selection"));
    m_speakKey->setProperty("componentName", QStringLiteral("shelf-shell"));
    m_speakKey->setProperty("componentDisplayName", QStringLiteral("Shelf"));
    connect(m_speakKey, &QAction::triggered, this, &ShellState::speakKey);
    if (std::exchange(m_speakKeyOn, false))
        setSpeakKey(true);
    // press/release of Opt+Space (kglobalaccel reports both; `triggered` alone can't tell hold from tap)
    connect(KGlobalAccel::self(), &KGlobalAccel::globalShortcutActiveChanged, this, [this](QAction *a, bool active) {
        if (a && a == m_voiceAction)
            Q_EMIT voiceKey(active);
    });
}

void ShellState::setSpotlightOpen(bool v)
{
    if (m_spotlight == v) return;
    m_spotlight = v;
    if (v) { setControlCenterOpen(false); setNotificationCenterOpen(false); setOpenMenu({}); }
    Q_EMIT spotlightOpenChanged();
}
void ShellState::setSpotlightQuery(const QString &q) { if (m_query != q) { m_query = q; Q_EMIT spotlightQueryChanged(); } }
void ShellState::setControlCenterOpen(bool v)
{
    if (m_cc == v) return;
    m_cc = v;
    if (v) { setSpotlightOpen(false); setOpenMenu({}); setNotificationCenterOpen(false); }
    Q_EMIT controlCenterOpenChanged();
}
void ShellState::setNotificationCenterOpen(bool v)
{
    if (m_nc == v) return;
    m_nc = v;
    if (v) { setSpotlightOpen(false); setOpenMenu({}); setControlCenterOpen(false); }
    Q_EMIT notificationCenterOpenChanged();
}
void ShellState::ToggleNotificationCenter() { setNotificationCenterOpen(!m_nc); }

void ShellState::sendKeys(const QString &chord)
{
    static KeySender *sender = new KeySender(qApp);
    if (KeyChord::parse(chord).isEmpty()) {
        qWarning("sendKeys: unknown chord %s", qPrintable(chord));
        return;
    }
    // the dropdown held the keyboard and KWin activates nothing when it lets go: hand the front window its focus
    // back, then type once the activation has landed
    WindowTracker::create(nullptr, nullptr)->refocusActive();
    QTimer::singleShot(int(shelf::tokens::menuKeys_delayMs), this, [chord] {
        if (!sender->send(chord))
            qWarning("sendKeys: KWin offers no fake input; %s not sent", qPrintable(chord));
    });
}

void ShellState::setKeyboardApp(const QString &appId)
{
    // only the session's own shell: keyd is system-wide, so a nested or test shell would change the live keyboard
    static const bool live = AppsModel::runsAsShellService();
    if (!live || m_keydAppsMissing || appId == m_keyboardApp)
        return;
    m_keyboardApp = appId;
    const QString name = QStringLiteral("org.shelf.KeydApps1");
    auto m = QDBusMessage::createMethodCall(name, QStringLiteral("/KeydApps1"), name, QStringLiteral("SetActiveApp"));
    m << appId;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (!w->isError())
            return;
        qWarning("per-app Cmd keys are off (shelf-keyd-appd: %s)", qPrintable(w->error().message()));
        // shelf-keyd isn't installed, or keyd isn't running: don't ask on every app switch forever
        if (w->error().type() == QDBusError::ServiceUnknown || ++m_keydAppsErrors >= 3)
            m_keydAppsMissing = true;
        m_keyboardApp = QStringLiteral("?");
    });
}

void ShellState::kwinShortcut(const QString &name) const
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"),
                                                    QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"));
    m << name;
    QDBusConnection::sessionBus().asyncCall(m);
}

void ShellState::SwitcherNext()
{
    if (!m_switcher) {
        CloseAll();
        m_switcher = true;
        m_switcherIndex = 1;   // first press selects the previous app, as on macOS
    } else {
        ++m_switcherIndex;     // QML wraps it to the app count
    }
    Q_EMIT switcherChanged();
}
void ShellState::SwitcherPrev()
{
    if (!m_switcher) {
        CloseAll();
        m_switcher = true;
        m_switcherIndex = -1;
    } else {
        --m_switcherIndex;
    }
    Q_EMIT switcherChanged();
}
void ShellState::SwitcherCommit()
{
    if (!m_switcher)
        return;
    m_switcher = false;
    Q_EMIT switcherChanged();
    Q_EMIT switcherCommitted(m_switcherIndex);
}
void ShellState::SwitcherCancel()
{
    if (!m_switcher)
        return;
    m_switcher = false;
    Q_EMIT switcherChanged();
}
bool ShellState::ActivateApp(const QString &appId)
{
    auto *t = WindowTracker::instance();
    return t && !appId.isEmpty() && t->activateApp(appId);
}

void ShellState::FocusMenuBar()
{
    const bool again = m_menuFocus;
    CloseAll();
    if (again)
        return;
    setMenuBarFocused(true);
    Q_EMIT menuBarFocusRequested();
    Q_EMIT menuAtRequested(0);
    if (m_menu.isEmpty())   // no bar answered
        setMenuBarFocused(false);
}
bool ShellState::optionHeld() const
{
    return QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier;
}
bool ShellState::cmdHeld() const
{
    return QGuiApplication::queryKeyboardModifiers() & Qt::MetaModifier;
}
void ShellState::ShowHud(const QString &kind, double value)
{
    m_hudKind = kind;
    m_hudValue = std::clamp(value, 0.0, 1.0);
    ++m_hudSerial;
    Q_EMIT hudChanged();
}
void ShellState::setOpenMenu(const QString &m)
{
    if (m_menu == m) return;
    m_menu = m;
    if (m.isEmpty()) {
        m_menuKeepsNc = false;
        setMenuBarFocused(false);
    } else {
        setSpotlightOpen(false);
        setControlCenterOpen(false);
        if (!m_menuKeepsNc)
            setNotificationCenterOpen(false);
    }
    Q_EMIT openMenuChanged();
}
void ShellState::setActiveApp(const QString &a) { if (m_app != a) { m_app = a; Q_EMIT activeAppChanged(); } }
void ShellState::setDark(bool d)
{
    if (m_dark == d)
        return;
    m_dark = d;
    ShellSettings::create(nullptr, nullptr)->setAppearance(d ? QStringLiteral("dark") : QStringLiteral("light"));
    applySystemAppearance();
    Q_EMIT darkChanged();
}

void ShellState::ToggleSpotlight() { setSpotlightOpen(!m_spotlight); }
void ShellState::ShowSpotlight(const QString &query) { setSpotlightQuery(query); setSpotlightOpen(true); }
void ShellState::ToggleControlCenter() { setControlCenterOpen(!m_cc); }
void ShellState::Quit()
{
    qInfo("asked to quit over D-Bus (a new shelf-shell --replace takes over)");
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}

void ShellState::CloseAll()
{
    setSpotlightOpen(false);
    setControlCenterOpen(false);
    setNotificationCenterOpen(false);
    setOpenMenu({});
    closeStack();
    if (m_apps) { m_apps = false; Q_EMIT appsOpenChanged(); }
}

void ShellState::openStackAt(const QString &id, qreal x, qreal y)
{
    const bool toggle = m_openStack == id;
    CloseAll();
    if (toggle)
        return;   // clicking an open stack's tile closes it, as on macOS
    m_openStack = id;
    m_stackAnchor = QPointF(x, y);
    Q_EMIT openStackChanged();
}
void ShellState::SetDark(bool dark) { setDark(dark); }
void ShellState::OpenMenu(const QString &menu) { setOpenMenu(menu); }

// Wallpapers are large PNGs; decode each once into a small thumbnail that all colour sampling shares.
static QImage thumbnail(const QUrl &image)
{
    static QHash<QString, QImage> cache;
    const QString path = image.toLocalFile();
    if (auto it = cache.constFind(path); it != cache.constEnd())
        return *it;
    // PNG can't decode at a reduced size, so a 4K wallpaper costs ~300 ms on the GUI thread before the first frame.
    // The 256x160 thumbnail is kept on disk, keyed by path + mtime + size: only a new wallpaper pays.
    const QFileInfo fi(path);
    const QString key = QString::fromLatin1(QCryptographicHash::hash(
        (fi.absoluteFilePath() + u'|' + QString::number(fi.lastModified().toMSecsSinceEpoch()) + u'|'
         + QString::number(fi.size())).toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString thumbDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/shelf/thumbs");
    const QString thumbFile = thumbDir + u'/' + key + QStringLiteral(".png");
    QImage img(thumbFile);
    if (img.isNull()) {
        QImageReader reader(path);
        if (reader.size().isValid())
            reader.setScaledSize(QSize(256, 160)); // decoders that support it (JPEG) skip most of the work
        img = reader.read();
        if (!img.isNull()) {
            img = img.scaled(256, 160, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            QDir().mkpath(thumbDir);
            img.save(thumbFile);
        }
    }
    if (!img.isNull())
        img = img.convertToFormat(QImage::Format_RGB32);
    cache.insert(path, img);
    return img;
}

qreal ShellState::imageLuminance(const QUrl &image, qreal x, qreal y, qreal w, qreal h) const
{
    static QHash<QString, qreal> cache;
    const QString key = image.toString() + QStringLiteral("|%1,%2,%3,%4").arg(x).arg(y).arg(w).arg(h);
    if (auto it = cache.constFind(key); it != cache.constEnd())
        return *it;
    const QImage img = thumbnail(image);
    if (img.isNull())
        return 0.5;
    const QRect r = QRectF(x * img.width(), y * img.height(), std::max(1.0, w * img.width()), std::max(1.0, h * img.height()))
                        .toAlignedRect().intersected(img.rect());
    double sum = 0;
    for (int yy = r.top(); yy <= r.bottom(); ++yy)
        for (int xx = r.left(); xx <= r.right(); ++xx) {
            const QRgb p = img.pixel(xx, yy);
            sum += (0.2126 * qRed(p) + 0.7152 * qGreen(p) + 0.0722 * qBlue(p)) / 255.0;
        }
    const qreal lum = sum / std::max(1, r.width() * r.height());
    cache.insert(key, lum);
    return lum;
}

QColor ShellState::imageColor(const QUrl &image, qreal x, qreal y, qreal w, qreal h) const
{
    const QImage img = thumbnail(image);
    if (img.isNull())
        return QColor(128, 128, 128);
    const QRect r = QRectF(x * img.width(), y * img.height(), std::max(1.0, w * img.width()), std::max(1.0, h * img.height()))
                        .toAlignedRect().intersected(img.rect());
    double rs = 0, gs = 0, bs = 0;
    for (int yy = r.top(); yy <= r.bottom(); ++yy)
        for (int xx = r.left(); xx <= r.right(); ++xx) {
            const QRgb p = img.pixel(xx, yy);
            rs += qRed(p); gs += qGreen(p); bs += qBlue(p);
        }
    const double n = std::max(1, r.width() * r.height());
    return QColor(int(rs / n), int(gs / n), int(bs / n));
}

// so that they start with their picture; again when another alert sound or output is chosen
void ShellState::prepareSounds() const
{
    const auto *settings = ShellSettings::create(nullptr, nullptr);
    const AssetPaths paths;
    QStringList files;
    for (const char *id : {"volume-tick", "notification", "screenshot", "trash"}) {
        const QString what = settings->soundPlan(QLatin1String(id)).value(QStringLiteral("id")).toString();
        if (const QUrl f = what.startsWith(u'/') ? QUrl::fromLocalFile(what) : paths.sound(what); !f.isEmpty() && !files.contains(f.toLocalFile()))
            files << f.toLocalFile();
    }
    SoundPlayer::instance().prepare(files, settings->soundEffectsDevice());
}

void ShellState::playSound(const QString &id) const
{
    // Settings > Sound decides whether it plays, which alert sound, how loud and on which output
    const QVariantMap plan = ShellSettings::create(nullptr, nullptr)->soundPlan(id);
    if (!plan.value(QStringLiteral("play")).toBool())
        return;
    const QString what = plan.value(QStringLiteral("id")).toString();
    AssetPaths paths;
    QUrl f = what.startsWith(u'/') ? QUrl::fromLocalFile(what) : paths.sound(what);   // ids, or a file (sound-file hint)
    if (f.isEmpty() && what != id)
        f = paths.sound(id);   // chosen alert sound missing from the asset pack: Shelf's own
    if (f.isEmpty())
        return;
    if (FileSaver::running() && SoundPlayer::instance().play(f.toLocalFile(), plan.value(QStringLiteral("volume")).toReal(), plan.value(QStringLiteral("device")).toString()))
        return;
    const QStringList players{QStringLiteral("pw-play"), QStringLiteral("paplay")};
    for (const QString &player : players)
        if (AppsModel::hasExecutable(player)) {
            Launch::detached(player, ShellSettings::playerArguments(player, f.toLocalFile(),
                                                                           plan.value(QStringLiteral("volume")).toReal(),
                                                                           plan.value(QStringLiteral("device")).toString()));
            return;
        }
}

// ------------------------------------------------------------------ SystemStatus
SystemStatus::SystemStatus(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(10000);
    connect(&m_timer, &QTimer::timeout, this, &SystemStatus::refresh);
    m_soon.setSingleShot(true);
    m_soon.setInterval(300);
    connect(&m_soon, &QTimer::timeout, this, &SystemStatus::refresh);
    QTimer::singleShot(0, this, &SystemStatus::watchServices);
    QTimer::singleShot(0, this, &SystemStatus::refresh);  // off the startup path (PATH lookups + process spawns)
    m_dimApply.setSingleShot(true);
    m_dimApply.setInterval(60);
    connect(&m_dimApply, &QTimer::timeout, this, &SystemStatus::applyBrightness);
    Startup::later(this, "brightness", [this] { probeBrightness(); });
}

// Polling nmcli and wpctl every 10 s cost 18 processes a minute with nobody looking. NetworkManager and BlueZ say when
// something changed; a battery has no such signal here and keeps a slow timer.
void SystemStatus::watchServices()
{
    readBattery();
    if (m_batteryPresent) {
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [this] { readBattery(); Q_EMIT changed(); });
        t->start(30000);
    }
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return;
    const QString nm = QStringLiteral("org.freedesktop.NetworkManager"), bluez = QStringLiteral("org.bluez");
    const QString props = QStringLiteral("org.freedesktop.DBus.Properties"), changed = QStringLiteral("PropertiesChanged");
    const QString objects = QStringLiteral("org.freedesktop.DBus.ObjectManager");
    bus.connect(nm, QStringLiteral("/org/freedesktop/NetworkManager"), props, changed, this, SLOT(refreshSoon()));
    bus.connect(bluez, QString(), props, changed, {QStringLiteral("org.bluez.Adapter1")}, QString(), this, SLOT(refreshSoon()));
    bus.connect(bluez, QStringLiteral("/"), objects, QStringLiteral("InterfacesAdded"), this, SLOT(refreshSoon()));
    bus.connect(bluez, QStringLiteral("/"), objects, QStringLiteral("InterfacesRemoved"), this, SLOT(refreshSoon()));
    auto *owners = new QDBusServiceWatcher(this);
    owners->setConnection(bus);
    owners->setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    owners->addWatchedService(nm);
    owners->addWatchedService(bluez);
    connect(owners, &QDBusServiceWatcher::serviceOwnerChanged, this, &SystemStatus::refreshSoon);
}

void SystemStatus::setWatched(bool on)
{
    if (on) {
        refresh();
        m_timer.start();
    } else {
        m_timer.stop();
    }
}

void SystemStatus::readVolume(std::function<void()> then)
{
    runAsync(QStringLiteral("wpctl"), {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@")}, [this](const QString &out) {
        // "Volume: 0.45 [MUTED]"
        m_volume = out.section(u' ', 1, 1).toDouble();
        m_volumeRead.start();
        Q_EMIT changed();
    }, std::move(then));
}

void SystemStatus::stepVolume(qreal delta)
{
    m_volumeSteps.append(delta);
    if (m_volumeSteps.size() > 1)
        return;   // the read under way applies it
    const auto apply = [this] {
        for (const qreal d : std::exchange(m_volumeSteps, {}))
            setVolume(d != 0 ? m_volume + d : m_volume > 0 ? 0 : 0.5);
        Q_EMIT volumeStepped();
    };
    if (m_volumeRead.isValid() && m_volumeRead.elapsed() < 2000)
        apply();   // key repeat: our own value is current
    else
        readVolume(apply);
}

void SystemStatus::probeBrightness()
{
    runAsync(QStringLiteral("kscreen-doctor"), {QStringLiteral("-j")}, [this](const QString &out) {
        const Brightness::Outputs b = Brightness::parseKScreen(out.toUtf8());
        m_dimOutputs = b.names;
        if (b.value >= 0) {
            m_brightness = b.value;
            Q_EMIT changed();
            return;
        }
        runAsync(QStringLiteral("brightnessctl"), {QStringLiteral("--class=backlight"), QStringLiteral("-m")}, [this](const QString &o) {
            const QStringList f = o.trimmed().split(u',');   // device,class,current,percent,max
            m_backlight = f.size() > 3 && f[1] == u"backlight";
            if (m_backlight) {
                m_brightness = f[3].chopped(1).toDouble() / 100.0;
                Q_EMIT changed();
            }
        });
    });
}

void SystemStatus::applyBrightness()
{
    if (!m_dimOutputs.isEmpty())
        runAsync(QStringLiteral("kscreen-doctor"), Brightness::kscreenArgs(m_dimOutputs, m_brightness), nullptr);
    else if (m_backlight)
        runAsync(QStringLiteral("brightnessctl"), {QStringLiteral("--class=backlight"), QStringLiteral("set"),
                                                   QString::number(int(m_brightness * 100)) + u'%'}, nullptr);
}

void SystemStatus::runAsync(const QString &program, const QStringList &args, std::function<void(const QString &)> done,
                            std::function<void()> then)
{
    if (!AppsModel::hasExecutable(program)) {
        if (then)
            then();
        return;
    }
    // One poll per command line at a time: a status tool that hangs must not pile up a new process every 10 s.
    // (bluetoothctl with no controller/bluetoothd waited forever on its open stdin pipe; after an hour the shell ran
    // out of file descriptors and Wayland killed it.)
    const QString key = program + u' ' + args.join(u' ');
    if (m_running.contains(key)) {
        if (then)
            then();
        return;
    }
    m_running.insert(key);
    // Not from this thread: starting a program lasts until it runs, and on a busy computer that was half a second (stallwatch)
    if (FileSaver::running()) {
        static auto *pool = [] { auto *p = new QThreadPool; p->setMaxThreadCount(4); return p; }();
        pool->start([me = QPointer<SystemStatus>(this), program, args, done, then, key] {
            QProcess p;
            p.setStandardInputFile(QProcess::nullDevice());
            p.start(program, args);
            const bool ok = p.waitForFinished(5000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
            if (p.state() != QProcess::NotRunning) {
                p.kill();
                p.waitForFinished(1000);
            }
            QMetaObject::invokeMethod(qApp, [me, ok, out = QString::fromUtf8(p.readAllStandardOutput()), done, then, key] {
                if (!me)
                    return;
                me->m_running.remove(key);
                if (ok && done)
                    done(out);
                if (then)
                    then();
            }, Qt::QueuedConnection);
        });
        return;
    }
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());   // interactive CLIs (bluetoothctl) exit on EOF instead of waiting
    auto *watchdog = new QTimer(p);
    watchdog->setSingleShot(true);
    connect(watchdog, &QTimer::timeout, p, [p] { p->kill(); });
    watchdog->start(5000);
    connect(p, &QProcess::finished, this, [this, p, done, then, key](int code, QProcess::ExitStatus status) {
        m_running.remove(key);
        if (status == QProcess::NormalExit && code == 0 && done)
            done(QString::fromUtf8(p->readAllStandardOutput()));
        if (then)
            then();
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, then, key](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_running.remove(key);
            if (then)
                then();
            p->deleteLater();
        }
    });
    p->start(program, args);
}

void SystemStatus::readBattery()
{
    const Hardware::Charge c = Hardware::charge();
    m_batteryPresent = c.present;
    m_battery = c.percent;
    m_charging = c.charging;
}

// The keyboard's own key changes it too, and nothing tells about that: read again whenever Control Center looks
void SystemStatus::readKeyLight()
{
    const auto now = Hardware::keyLights();
    const auto same = [](const Hardware::KeyLight &a, const Hardware::KeyLight &b) { return a.name == b.name && a.level == b.level && a.max == b.max; };
    if (std::equal(now.cbegin(), now.cend(), m_keyLights.cbegin(), m_keyLights.cend(), same))
        return;
    m_keyLights = now;
    Q_EMIT keyLightChanged();
}

// logind lets the person in front of the computer do this without a password; /sys itself is root's
void SystemStatus::setKeyLight(qreal v)
{
    bool moved = false;
    for (Hardware::KeyLight &k : m_keyLights) {
        const int level = int(std::lround(std::clamp(v, 0.0, 1.0) * k.max));
        if (level == k.level)
            continue;
        k.level = level;
        moved = true;
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1/session/auto"),
                                                        QStringLiteral("org.freedesktop.login1.Session"), QStringLiteral("SetBrightness"));
        m << QStringLiteral("leds") << k.name << quint32(level);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
            if (w->isError())
                readKeyLight();   // refused: show what it really is
            w->deleteLater();
        });
    }
    if (moved)
        Q_EMIT keyLightChanged();
}

void SystemStatus::refresh()
{
    readBattery();
    readKeyLight();
    if (!m_demo) {   // demo owns the network state (seeded by applyDemo, changed by the toggles)
    runAsync(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("TYPE,STATE,CONNECTION"),
                                       QStringLiteral("device")}, [this](const QString &out) {
        const Hardware::Network n = Hardware::network(out);
        m_ssid = n.ssid;
        m_ethernet = n.ethernet;
        m_wifiAvailable = n.wifi;
        Q_EMIT changed();
    });
    runAsync(QStringLiteral("nmcli"), {QStringLiteral("radio"), QStringLiteral("wifi")}, [this](const QString &out) {
        m_wifiOn = out.trimmed() == u"enabled";
        Q_EMIT changed();
    });
    }
    readVolume();
    m_btAvailable = ControlDetails::bluetoothPresent();
    m_hasWifi = Hardware::hasWifi();
    m_hasBluetooth = Hardware::hasBluetooth();
    m_hasTouchpad = Hardware::hasTouchpad();
    if (!m_btAvailable)
        m_bt = false;   // and no bluetoothctl: without bluetoothd it hangs until the watchdog kills it
    else
        runAsync(QStringLiteral("bluetoothctl"), {QStringLiteral("show")}, [this](const QString &out) {
            m_bt = out.contains(QStringLiteral("Powered: yes"));
            Q_EMIT changed();
        });
    Q_EMIT changed();
}

QStringList SystemStatus::absent() const
{
    QStringList out;
    if (m_demo)
        return out;
    if (!m_hasWifi)
        out << QStringLiteral("wifi");
    if (!m_hasBluetooth)
        out << QStringLiteral("bluetooth");
    if (!canDim())
        out << QStringLiteral("display");
    return out;
}

void SystemStatus::applyDemo()
{
    m_demo = true;
    m_wifiOn = true;
    m_wifiAvailable = true;
    m_ssid = QStringLiteral("Home-5G");
    Q_EMIT changed();
}

void SystemStatus::setWifiEnabled(bool on)
{
    m_wifiOn = on;
    if (m_demo)
        m_ssid = on ? QStringLiteral("Home-5G") : QString();
    Q_EMIT changed();
    runAsync(QStringLiteral("nmcli"), {QStringLiteral("radio"), QStringLiteral("wifi"), on ? QStringLiteral("on") : QStringLiteral("off")}, nullptr);
}

void SystemStatus::setBluetoothOn(bool on)
{
    m_bt = on;
    Q_EMIT changed();
    runAsync(QStringLiteral("bluetoothctl"), {QStringLiteral("power"), on ? QStringLiteral("on") : QStringLiteral("off")}, nullptr);
}

void SystemStatus::setVolume(qreal v)
{
    m_volume = std::clamp(v, 0.0, 1.0);
    m_volumeRead.start();
    Q_EMIT changed();
    runAsync(QStringLiteral("wpctl"), {QStringLiteral("set-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@"), QString::number(m_volume, 'f', 2)}, nullptr);
}

void SystemStatus::setBrightness(qreal v)
{
    m_brightness = std::clamp(v, 0.0, 1.0);
    Q_EMIT changed();
    m_dimApply.start();
}

void ShellState::publishWallpaper(const QUrl &url)
{
    const QString target = url.toLocalFile();
    if (target.isEmpty())
        return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/shelf");
    QDir().mkpath(dir);
    const QString link = dir + QStringLiteral("/lock-wallpaper");
    if (QFileInfo(link).symLinkTarget() == QFileInfo(target).absoluteFilePath())
        return;
    QFile::remove(link);   // our own symlink in our own cache dir
    QFile::link(target, link);
}

void ShellState::publishSpaces(const QVariantMap &pictures)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/shelf"), file = dir + QStringLiteral("/spaces.ini");
    if (pictures.isEmpty()) {
        QFile::remove(file);
        return;
    }
    QDir().mkpath(dir);
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write("[Spaces]\n");
    for (auto it = pictures.cbegin(); it != pictures.cend(); ++it)   // an encoded address: no quotes or backslashes in it
        f.write(it.key().toLatin1() + "=\"" + it.value().toUrl().toEncoded() + "\"\n");
    f.commit();
}

void ShellState::publishSaver(const QUrl &light, const QUrl &dark, const QString &mainDisplay)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/shelf");
    QDir().mkpath(dir);
    IniFile s(dir + QStringLiteral("/saver.ini"));
    const std::pair<const char *, QString> values[] = {
        {"Saver/light", light.toLocalFile()}, {"Saver/dark", dark.toLocalFile()}, {"Saver/main", mainDisplay}};
    for (const auto &[key, value] : values)
        if (s.value(QLatin1String(key)).toString() != value)
            s.setValue(QLatin1String(key), value);
}

// Start Screen Saver by hand (hot corner, Spotlight): it is the lock screen that starts, now, with the saver on it. The
// lock screen's QML takes the note for its own when it is a few seconds old. The wait lets the hand that chose it rest:
// where no password is asked for, KWin ends the lock at the first movement.
static void startScreenSaver()
{
    const QString dir = LockFeed::defaultDir();
    if (!dir.isEmpty() && QDir().mkpath(dir)) {
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QSettings s(dir + QStringLiteral("/saver.ini"), QSettings::IniFormat);
        s.setValue(QStringLiteral("Saver/start"), QDateTime::currentMSecsSinceEpoch());
    }
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"),
        QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("Lock")));
}

static void suspendNow()
{
    auto m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                            QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("Suspend"));
    m << false;   // not interactive: polkit decides, no auth prompt
    QDBusConnection::systemBus().asyncCall(m);
}

void ShellState::askAboutSleep(int limitMs, std::function<void(const QByteArray &)> done)
{
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    auto once = [done, answered = std::make_shared<bool>(false)](const QByteArray &json) {
        if (!std::exchange(*answered, true))
            done(json);
    };
    // the answer doesn't wait for the process to be gone: one that hangs in the kernel can't be killed
    QTimer::singleShot(limitMs, p, [p, once] { p->kill(); once({}); });
    connect(p, &QProcess::finished, this, [p, once](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        once(status == QProcess::NormalExit && code == 0 ? p->readAllStandardOutput() : QByteArray());
    });
    connect(p, &QProcess::errorOccurred, this, [p, once](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;   // finished() follows
        p->deleteLater();
        once({});
    });
    p->start(QStringLiteral("shelf-sleep-check"), {QStringLiteral("--json")});
}

void ShellState::sessionAction(const QString &action)
{
    CloseAll();
    const int asked = ++m_sessionAsked;
    if (action == QLatin1String("lock")) {
        // org.freedesktop.ScreenSaver is served by KWin's screen locker (ksld); kscreenlocker_greet shows our theme
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"),
            QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("Lock")));
    } else if (action == QLatin1String("screensaver")) {
        QTimer::singleShot(500, this, &startScreenSaver);
    } else if (action == QLatin1String("switch-user")) {
        UserSwitch::instance()->start();   // locks first
    } else if (action == QLatin1String("sleep")) {
        if (s_demo) {
            suspendNow();
            return;
        }
        askAboutSleep(1500, [this, asked](const QByteArray &json) {
            // chosen again or something else meanwhile: only the last one counts. An older one could come through after
            // the computer woke up and send it back to sleep, or take the place of the Shut Down dialog
            if (asked != m_sessionAsked)
                return;
            m_sleepWarning = SleepReport::warning(json);
            if (m_sleepWarning.isEmpty()) {
                suspendNow();
                return;
            }
            m_confirm = QStringLiteral("sleep");
            Q_EMIT confirmSessionChanged();
        });
    } else if (action == QLatin1String("restart") || action == QLatin1String("shutdown") || action == QLatin1String("logout")) {
        setReopenWindows(readReopenWindows());   // the check box shows what the next login will do
        m_confirm = action;
        Q_EMIT confirmSessionChanged();
    }
}

// "Reopen windows when logging back in" is ksmserver's login mode: restorePreviousLogout saves the session at this
// logout and restores it at the next login; emptySession starts clean. "restoreSavedSession" (a manually saved
// session) also reopens windows, so it counts as on and is left alone while the box stays on.
bool ShellState::readReopenWindows()
{
    const KConfig cfg(QStringLiteral("ksmserverrc"), KConfig::NoGlobals);
    return cfg.group(QStringLiteral("General")).readEntry("loginMode", QStringLiteral("restorePreviousLogout"))
        != QLatin1String("emptySession");
}

void ShellState::writeReopenWindows(bool on)
{
    if (on == readReopenWindows())
        return;   // never rewrite ksmserverrc for nothing
    // at once, not through FileSaver: the logout that reads it is asked for next
    KConfig cfg(QStringLiteral("ksmserverrc"), KConfig::NoGlobals);
    cfg.group(QStringLiteral("General")).writeEntry("loginMode", on ? QStringLiteral("restorePreviousLogout") : QStringLiteral("emptySession"));
    cfg.sync();
}

static QString trashDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash"); }

void ShellState::watchTrash()
{
    auto *w = new QFileSystemWatcher(this);
    auto rearm = [this, w] {
        const QString base = trashDir(), files = base + QStringLiteral("/files");
        for (const QString &p : {QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation), base, files})
            if (QFileInfo::exists(p) && !w->directories().contains(p))
                w->addPath(p);   // parents too: Trash/files may not exist until the first file is trashed
        updateTrash();
    };
    connect(w, &QFileSystemWatcher::directoryChanged, this, rearm);
    rearm();
}

void ShellState::updateTrash()
{
    const bool full = !QDir(trashDir() + QStringLiteral("/files")).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    if (full != m_trashFull) {
        m_trashFull = full;
        Q_EMIT trashChanged();
    }
}

void ShellState::openTrash() const
{
    openLocation(QStringLiteral("trash:/"));
}

void ShellState::openLocation(const QString &url) const
{
    // Shelf's Finder when installed (one instance: a running Finder opens a new window); else the desktop file
    // manager (Dolphin, Nautilus, ... all speak trash:/)
    if (!QStandardPaths::findExecutable(QStringLiteral("shelf-finder")).isEmpty()
        && Launch::detached(QStringLiteral("shelf-finder"), {url}))
        return;
    if (!Launch::detached(QStringLiteral("xdg-open"), {url}))
        Launch::detached(QStringLiteral("gio"), {QStringLiteral("open"), url});
}

void ShellState::revealFile(const QString &url) const
{
    if (!QStandardPaths::findExecutable(QStringLiteral("shelf-finder")).isEmpty()
        && Launch::detached(QStringLiteral("shelf-finder"), {QStringLiteral("--select"), url}))
        return;
    openLocation(QUrl(url).adjusted(QUrl::RemoveFilename).toString());
}

void ShellState::commitSession()
{
    const QString a = m_confirm;
    m_confirm.clear();
    Q_EMIT confirmSessionChanged();
    if (a == QLatin1String("empty-trash")) {
        DesktopFiles::create(nullptr, nullptr)->forget();   // Cmd+Z can't take this back, and must not take back something else
        // gio empties every trash the user has (home and per-volume .Trash-UID); without gio, the home trash only
        auto *p = new QProcess(this);
        // Whatever gio left in the home trash goes too: without gvfs it prints "trash:: Operation not supported" yet
        // exits 0, and if gio is missing it never runs (errorOccurred -> finished isn't emitted, handled below).
        auto finish = [this, p] {
            {
                for (const char *sub : {"files", "info", "expunged"}) {
                    QDir d(trashDir() + u'/' + QLatin1String(sub));
                    for (const QFileInfo &fi : d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
                        fi.isDir() && !fi.isSymLink() ? QDir(fi.absoluteFilePath()).removeRecursively() : QFile::remove(fi.absoluteFilePath());
                }
            }
            playSound(QStringLiteral("trash"));
            updateTrash();
            p->deleteLater();
        };
        connect(p, &QProcess::finished, this, finish);
        connect(p, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finish(); });
        p->start(QStringLiteral("gio"), {QStringLiteral("trash"), QStringLiteral("--empty")});
        return;
    }
    if (a == QLatin1String("sleep")) {
        suspendNow();
        return;
    }
    // ksmserver closes apps (they may still cancel, e.g. unsaved documents) and then logs out / reboots / halts
    const QString method = a == QLatin1String("restart") ? QStringLiteral("logoutAndReboot")
                         : a == QLatin1String("shutdown") ? QStringLiteral("logoutAndShutdown")
                         : a == QLatin1String("logout") ? QStringLiteral("logout") : QString();
    if (method.isEmpty())
        return;
    if (!s_demo)
        writeReopenWindows(m_reopenWindows);   // ksmserver reads loginMode when it logs out
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.Shutdown"), QStringLiteral("/Shutdown"), QStringLiteral("org.kde.Shutdown"), method));
}

// shelf-glass publishes its quality level on KWin's bus name. Off (0) means no blur behind any Shelf surface, so
// glass tints that assume a blurred backdrop would leave text over sharp window content: switch to the Reduce
// Transparency fills instead. No effect object (plain Plasma, nested harness without the plugin) = leave glass on.
void ShellState::watchGlass()
{
    if (m_glassOff && !s_demo)   // Safe Mode
        ShellSettings::create(nullptr, nullptr)->setFlatGlass(true);
    auto bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.kde.KWin"), path = QStringLiteral("/ShelfGlass"),
                  iface = QStringLiteral("org.shelf.Glass");
    bus.connect(service, path, iface, QStringLiteral("QualityChanged"), this, SLOT(onGlassQualityChanged(int)));
    bus.connect(service, path, iface, QStringLiteral("DesktopRevealedChanged"), this,
                SLOT(onDesktopRevealedChanged(bool)));
    bus.connect(service, path, iface, QStringLiteral("ShellGesture"), this,
                SLOT(onShellGesture(QString,double,bool)));
    QDBusMessage get = QDBusMessage::createMethodCall(service, path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    get << iface << QStringLiteral("Quality");
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(get, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> r = *w;
        if (r.isValid())
            setGlassQuality(r.value().variant().toInt());
    });
}

void ShellState::onGlassQualityChanged(int quality) { setGlassQuality(quality); }

// Pinch with thumb + three fingers opens Apps, spread closes it, both 1:1; a spread with Apps closed reveals the
// desktop on release (IDEA.md 5.11).
void ShellState::onShellGesture(const QString &kind, double progress, bool ended)
{
    if (!m_gestureClock.isValid())
        m_gestureClock.start();
    if (m_appsGestureRole.isEmpty() && !ended) {
        if (kind == u"apps-pinch" && !m_apps)
            m_appsGestureRole = QStringLiteral("open");
        else if (kind == u"spread" && m_apps)
            m_appsGestureRole = QStringLiteral("close");
        else if (kind == u"spread")
            m_appsGestureRole = QStringLiteral("desktop");
        else
            return;
        m_appsSamples.clear();
    }
    if (m_appsGestureRole == u"desktop") {
        if (ended) {
            m_appsGestureRole.clear();
            if (progress >= 0.5)
                setDesktopRevealed(!m_desktopRevealed);
        }
        return;
    }
    if (m_appsGestureRole.isEmpty())
        return;
    const qint64 now = m_gestureClock.elapsed();
    if (!ended) {
        m_appsProgress = std::clamp(m_appsGestureRole == u"open" ? progress : 1.0 - progress, 0.0, 1.0);
        m_appsSamples << qMakePair(now, double(m_appsProgress));
        while (m_appsSamples.size() > 1 && now - m_appsSamples.first().first > 80)
            m_appsSamples.removeFirst();
        if (!m_appsTracking) {
            CloseAll();
            m_appsTracking = true;
        }
        Q_EMIT appsGestureChanged();
        return;
    }
    const bool stay = GestureSettle::stayOpen(m_appsSamples, now, m_appsProgress);
    m_appsGestureRole.clear();
    m_appsSamples.clear();
    if (stay != m_apps) {   // without CloseAll: nothing else opened during the gesture
        m_apps = stay;
        Q_EMIT appsOpenChanged();
    }
    m_appsTracking = false;
    Q_EMIT appsGestureChanged();
}

void ShellState::onDesktopRevealedChanged(bool revealed)
{
    if (revealed == m_desktopRevealed)
        return;
    m_desktopRevealed = revealed;
    Q_EMIT desktopRevealedChanged();
}

// The effect answers with DesktopRevealedChanged (only when something changed: with no app window to hide, a reveal
// does nothing). An effect without SetDesktopRevealed (an older shelf-glass) logs the D-Bus error and nothing moves.
void ShellState::setDesktopRevealed(bool on)
{
    if (on == m_desktopRevealed || !QDBusConnection::sessionBus().isConnected())
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                                       QStringLiteral("org.shelf.Glass"),
                                                       QStringLiteral("SetDesktopRevealed"));
    call << on;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w] {
        w->deleteLater();
        if (w->isError())
            qInfo("reveal desktop: shelf-glass can't (%s); install the current shelf-kwin",
                  qPrintable(w->error().message()));
    });
}

void ShellState::setGlassQuality(int q)
{
    const bool off = q <= 0;
    if (!s_demo)
        ShellSettings::create(nullptr, nullptr)->setFlatGlass(off);
    if (off == m_glassOff)
        return;
    m_glassOff = off;
    Q_EMIT glassOffChanged();
}

void ShellState::tellScreenshotDone(const QString &path)
{
    QDBusMessage m = QDBusMessage::createSignal(QStringLiteral("/Shell"), QStringLiteral("org.shelf.Shell"), QStringLiteral("ScreenshotDone"));
    m << path;
    QDBusConnection::sessionBus().send(m);
}

#include "shellstate.moc"
