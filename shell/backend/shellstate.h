#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QVariantList>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QColor>

#include <functional>

#include "hardware.h"

// Shell-wide UI state shared by every surface, exported on D-Bus as org.shelf.Shell /Shell so keyd bindings,
// the agent and tests can drive it:  busctl --user call org.shelf.Shell /Shell org.shelf.Shell ToggleSpotlight
class ShellState : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Shell")
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool spotlightOpen READ spotlightOpen WRITE setSpotlightOpen NOTIFY spotlightOpenChanged)
    Q_PROPERTY(QString spotlightQuery READ spotlightQuery WRITE setSpotlightQuery NOTIFY spotlightQueryChanged)
    Q_PROPERTY(bool controlCenterOpen READ controlCenterOpen WRITE setControlCenterOpen NOTIFY controlCenterOpenChanged)
    Q_PROPERTY(bool switcherOpen READ switcherOpen NOTIFY switcherChanged)
    Q_PROPERTY(bool appsOpen READ appsOpen WRITE setAppsOpen NOTIFY appsOpenChanged)
    // Apps follows a touchpad pinch (thumb + three fingers) 1:1 while appsTracking; appsProgress 0 closed .. 1 open
    // (shelf-glass ShellGesture). On release appsOpen settles by flick or halfway and the spring takes over.
    Q_PROPERTY(bool appsTracking READ appsTracking NOTIFY appsGestureChanged)
    Q_PROPERTY(qreal appsProgress READ appsProgress NOTIFY appsGestureChanged)
    // category to show when the Apps view opens (harness: --open apps:<category>); "" = all apps
    Q_PROPERTY(QString appsCategory READ appsCategory WRITE setAppsCategory NOTIFY appsCategoryChanged)
    Q_PROPERTY(int switcherIndex READ switcherIndex WRITE setSwitcherIndex NOTIFY switcherChanged)
    Q_PROPERTY(bool notificationCenterOpen READ notificationCenterOpen WRITE setNotificationCenterOpen NOTIFY notificationCenterOpenChanged)
    // HUD (IDEA.md 5.13): kind "volume" | "brightness"; QML shows it for 1.5 s whenever hudSerial changes
    Q_PROPERTY(QString hudKind READ hudKind NOTIFY hudChanged)
    Q_PROPERTY(qreal hudValue READ hudValue NOTIFY hudChanged)
    Q_PROPERTY(int hudSerial READ hudSerial NOTIFY hudChanged)
    Q_PROPERTY(QString openMenu READ openMenu WRITE setOpenMenu NOTIFY openMenuChanged)
    // Ctrl+F2: openMenu's title has the keyboard but its menu is still closed (Left/Right walk, Down or Return opens it)
    Q_PROPERTY(bool menuBarFocused READ menuBarFocused WRITE setMenuBarFocused NOTIFY menuBarFocusedChanged)
    Q_PROPERTY(qreal menuX MEMBER m_menuX NOTIFY menuXChanged)
    Q_PROPERTY(QString confirmSession READ confirmSession NOTIFY confirmSessionChanged)
    Q_PROPERTY(QString sleepWarning READ sleepWarning NOTIFY confirmSessionChanged)
    // the session alert's "Reopen windows when logging back in" (ksmserverrc [General] loginMode; written on commit)
    Q_PROPERTY(bool reopenWindows READ reopenWindows WRITE setReopenWindows NOTIFY reopenWindowsChanged)
    // openMenu == "context": a context menu (Dock, desktop) with these items at contextPos (screen coords);
    // contextUp opens it upward from the point (Dock menus sit above the icon).
    Q_PROPERTY(QVariantList contextItems MEMBER m_contextItems NOTIFY menuXChanged)
    Q_PROPERTY(QPointF contextPos MEMBER m_contextPos NOTIFY menuXChanged)
    Q_PROPERTY(bool contextUp MEMBER m_contextUp NOTIFY menuXChanged)
    // a menu from a side Dock opens beside the icon: "right" (left Dock: the menu's left edge at x) or "left" (right
    // Dock: its right edge at x), vertically centred on y; "" = the usual up/down placement
    Q_PROPERTY(QString contextSide MEMBER m_contextSide NOTIFY menuXChanged)
    // Dock Stacks: the open stack's id ("" = none) and the screen point it opens from (top centre of its tile)
    Q_PROPERTY(QString openStack READ openStack NOTIFY openStackChanged)
    Q_PROPERTY(QPointF stackAnchor MEMBER m_stackAnchor NOTIFY openStackChanged)
    Q_PROPERTY(QString activeApp READ activeApp WRITE setActiveApp NOTIFY activeAppChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    // shelf-glass's blur is off (quality level Off, or the effect isn't loaded): surfaces use Reduce Transparency fills
    Q_PROPERTY(bool glassOff READ glassOff NOTIFY glassOffChanged)
    // Reveal desktop (Edit Widgets, Click wallpaper to reveal desktop): shelf-glass hides the app windows and keeps
    // Shelf's surfaces (KWin's Show Desktop can't, kwin/effects/glass/desktopreveal.h). It ends by itself when an app
    // window comes forward (Dock click, Cmd+Tab); desktopRevealed follows the effect's DesktopRevealedChanged.
    Q_PROPERTY(bool desktopRevealed READ desktopRevealed NOTIFY desktopRevealedChanged)
    // The Dock Trash: full/empty icon follows ~/.local/share/Trash/files
    Q_PROPERTY(bool trashFull READ trashFull NOTIFY trashChanged)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)

public:
    void setSpeakKey(bool on);
    bool glassOff() const { return m_glassOff; }
    bool desktopRevealed() const { return m_desktopRevealed; }
    Q_INVOKABLE void setDesktopRevealed(bool on);
    explicit ShellState(QObject *parent = nullptr);
    static void setDemoMode(bool on);

    bool spotlightOpen() const { return m_spotlight; }
    QString spotlightQuery() const { return m_query; }
    bool controlCenterOpen() const { return m_cc; }
    bool notificationCenterOpen() const { return m_nc; }
    bool switcherOpen() const { return m_switcher; }
    bool appsOpen() const { return m_apps; }
    bool appsTracking() const { return m_appsTracking; }
    qreal appsProgress() const { return m_appsProgress; }
    void setAppsOpen(bool v) { if (v != m_apps) { if (v) CloseAll(); m_apps = v; Q_EMIT appsOpenChanged(); } }
    QString appsCategory() const { return m_appsCategory; }
    void setAppsCategory(const QString &c) { if (c != m_appsCategory) { m_appsCategory = c; Q_EMIT appsCategoryChanged(); } }
    int switcherIndex() const { return m_switcherIndex; }
    void setSwitcherIndex(int i) { if (i != m_switcherIndex) { m_switcherIndex = i; Q_EMIT switcherChanged(); } }
    // True while the Cmd (Meta) modifier is physically held; the switcher commits when it's released.
    Q_INVOKABLE bool cmdHeld() const;
    void setNotificationCenterOpen(bool v);
    QString hudKind() const { return m_hudKind; }
    qreal hudValue() const { return m_hudValue; }
    int hudSerial() const { return m_hudSerial; }
    QString openMenu() const { return m_menu; }
    bool menuBarFocused() const { return m_menuFocus; }
    void setMenuBarFocused(bool on) { if (on != m_menuFocus) { m_menuFocus = on; Q_EMIT menuBarFocusedChanged(); } }
    Q_INVOKABLE bool optionHeld() const;   // only while one of the shell's surfaces has the keyboard
    QString confirmSession() const { return m_confirm; }
    QString sleepWarning() const { return m_sleepWarning; }
    // asks shelf-sleep-check how the last sleep went; `done` gets its JSON, or nothing (not installed, too slow)
    void askAboutSleep(int limitMs, std::function<void(const QByteArray &)> done);
    bool reopenWindows() const { return m_reopenWindows; }
    void setReopenWindows(bool on) { if (on != m_reopenWindows) { m_reopenWindows = on; Q_EMIT reopenWindowsChanged(); } }
    bool trashFull() const { return m_trashFull; }
    Q_INVOKABLE void openTrash() const;
    Q_INVOKABLE void showForceQuit() { Q_EMIT forceQuitRequested(); }   // Apple menu > Force Quit…
    // Fallback menu items ("key:ctrl+c"): send the chord to the front app once the menu has let go of the keyboard
    Q_INVOKABLE void sendKeys(const QString &chord);
    // Per-app Cmd keys (IDEA.md 5.10): reports the app that gets the keyboard to shelf-keyd-appd, which loads
    // keyd/apps.conf's overrides for it. "" = the plain layout.
    Q_INVOKABLE void setKeyboardApp(const QString &appId);
    // Runs one of KWin's global shortcuts by name (Mission Control / App Exposé live in the KWin effect)
    Q_INVOKABLE void kwinShortcut(const QString &name) const;
    // A folder/URL in Shelf's Finder (shelf-finder <url>), falling back to xdg-open (Go menu, Trash)
    Q_INVOKABLE void openLocation(const QString &url) const;
    Q_INVOKABLE void revealFile(const QString &url) const;   // Show in Finder: the item selected in its folder
    // "Empty Trash" from the Dock: asks first (SessionDialog, confirmSession = "empty-trash"), like macOS
    Q_INVOKABLE void emptyTrash() { CloseAll(); m_confirm = QStringLiteral("empty-trash"); Q_EMIT confirmSessionChanged(); }
    QString activeApp() const { return m_app; }
    bool dark() const { return m_dark; }
    bool demo() const;
    QString userName() const;   // full name from passwd GECOS, else login (Apple menu "Log Out <name>…")
    Q_INVOKABLE void menuStep(int delta) { Q_EMIT menuStepRequested(delta); }

    void setSpotlightOpen(bool v);
    void setSpotlightQuery(const QString &q);
    void setControlCenterOpen(bool v);
    void setOpenMenu(const QString &m);
    void setActiveApp(const QString &a);
    void setDark(bool d);
    void applySystemAppearance();

    // Average luminance (0..1) of a normalised rect of an image; menu bar label colour follows the wallpaper.
    Q_INVOKABLE qreal imageLuminance(const QUrl &image, qreal x, qreal y, qreal w, qreal h) const;
    // Average colour of a normalised rect of an image (desktop widgets take a dimmed wallpaper tint).
    Q_INVOKABLE QColor imageColor(const QUrl &image, qreal x, qreal y, qreal w, qreal h) const;
    // Plays a Shelf sound id (pack or placeholder) through pw-play/paplay, fire-and-forget.
    Q_INVOKABLE void playSound(const QString &id) const;
    void prepareSounds() const;

public Q_SLOTS:
    Q_SCRIPTABLE void ToggleSpotlight();
    Q_SCRIPTABLE void ShowSpotlight(const QString &query);
    Q_SCRIPTABLE void ToggleControlCenter();
    // Settings > Menu Bar > "Add Controls…": Control Center opens in edit mode with the controls gallery
    Q_SCRIPTABLE void EditControlCenter() { setControlCenterOpen(true); Q_EMIT controlCenterEditRequested(); }
    Q_SCRIPTABLE void CloseAll();
    Q_SCRIPTABLE void Quit();   // shelf-shell --replace: step aside for a new shell
    QString openStack() const { return m_openStack; }
    Q_INVOKABLE void openStackAt(const QString &id, qreal x, qreal y);
    Q_INVOKABLE void closeStack() { if (!m_openStack.isEmpty()) { m_openStack.clear(); Q_EMIT openStackChanged(); } }
    // Points ~/.cache/shelf/lock-wallpaper at the current wallpaper (the lock screen can't load ShelfKit).
    Q_INVOKABLE void publishWallpaper(const QUrl &url);
    // ~/.cache/shelf/saver.ini for the lock screen's screen saver: its pictures ("" = the desktop's, lock-wallpaper) and
    // which display is the main one
    // For Mission Control, while every Space has its own: id -> picture; {} = one for all
    Q_INVOKABLE void publishSpaces(const QVariantMap &pictures);
    Q_INVOKABLE void publishSaver(const QUrl &light, const QUrl &dark, const QString &mainDisplay);
    // Apple-menu session actions (5.1). lock/sleep act at once (sleep asks first if the computer never came back from the last one); restart/shutdown/logout set confirmSession and the
    // confirmation dialog calls commitSession() (or the 60 s timer does, as on macOS).
    Q_INVOKABLE void sessionAction(const QString &action);
    Q_INVOKABLE void commitSession();
    Q_INVOKABLE void cancelSession() { if (!m_confirm.isEmpty()) { m_confirm.clear(); Q_EMIT confirmSessionChanged(); } }
    // keepNc: a menu opened from inside Notification Center (widget right-click) leaves NC open underneath
    Q_INVOKABLE void openContextMenu(const QVariantList &items, qreal x, qreal y, bool up, bool keepNc = false)
    {
        showContextMenu(items, x, y, up, keepNc, QString());
    }
    Q_INVOKABLE void openContextMenuBeside(const QVariantList &items, qreal x, qreal y, const QString &side)
    {
        showContextMenu(items, x, y, false, false, side);
    }
    void showContextMenu(const QVariantList &items, qreal x, qreal y, bool up, bool keepNc, const QString &side)
    {
        const bool keep = keepNc && m_nc;
        if (keep || (keepNc && m_apps)) { setOpenMenu({}); closeStack(); }   // the panel (or the Apps view) stays under it
        else CloseAll();
        m_menuKeepsNc = keep;
        m_contextItems = items;
        m_contextPos = QPointF(x, y);
        m_contextUp = up;
        m_contextSide = side;
        Q_EMIT menuXChanged();
        setOpenMenu(QStringLiteral("context"));
    }
    // The button that opened a menu is still down and the pointer moves (or it was let go): what the button went down on gets
    // those events and passes them on, in screen coordinates (MenuPopup.qml)
    Q_INVOKABLE void dragMenu(qreal x, qreal y, bool released) { if (!m_menu.isEmpty()) Q_EMIT menuDragged(x, y, released); }
    Q_SCRIPTABLE void ToggleNotificationCenter();
    // Cmd+Tab (5.3). Next/Prev open the switcher on first use; Commit activates the selection; Cancel closes.
    Q_SCRIPTABLE void ToggleApps() { setAppsOpen(!m_apps); }
    Q_SCRIPTABLE void Screenshot(int kind) { Q_EMIT screenshotRequested(kind); }
    // Jarvis' "+": the user picks an area (or a window with Space); the file's path comes back as ScreenshotDone, "" = given up
    Q_INVOKABLE void tellScreenshotDone(const QString &path);
    // brings a running app's windows forward, as a click in the Dock does (shelf-music); false: it has none
    Q_SCRIPTABLE bool ActivateApp(const QString &appId);
    Q_SCRIPTABLE void DockMenu(const QString &appId) { Q_EMIT dockMenuRequested(appId); }
    // open a Dock stack as if its tile were clicked (tests, keyboard access); the Dock knows where the tile is
    Q_SCRIPTABLE void OpenStack(const QString &id) { Q_EMIT stackRequested(id); }
    Q_SCRIPTABLE void Session(const QString &action) { sessionAction(action); }
    Q_SCRIPTABLE void SwitcherNext();
    Q_SCRIPTABLE void SwitcherPrev();
    Q_SCRIPTABLE void SwitcherCommit();
    Q_SCRIPTABLE void SwitcherCancel();
    Q_SCRIPTABLE void ShowHud(const QString &kind, double value);
    Q_SCRIPTABLE void SetDark(bool dark);
    Q_SCRIPTABLE bool IsDark() const { return m_dark; }   // Jarvis reads it before a Dark Mode change (Undo)
    // Jarvis answer card (IDEA.md 7.3): opens Spotlight in Ask mode; a non-empty question is asked at once.
    Q_SCRIPTABLE void ShowJarvis(const QString &question) { Q_EMIT jarvisRequested(question); }
    // Opt+Space push-to-talk (harness/tests can press and release it over D-Bus too)
    Q_SCRIPTABLE void VoiceKey(bool pressed) { Q_EMIT voiceKey(pressed); }
    // Write with Jarvis: "" = take the selection (primary selection, then the clipboard)
    Q_SCRIPTABLE void WriteWithJarvis(const QString &text) { Q_EMIT writeRequested(text, {}, {}); }
    // the same from the menu of a field in a Shelf app, which can take the result back (shelfkit/typing/textbridge.h)
    Q_SCRIPTABLE void WriteForField(const QString &text, const QString &service, const QString &id) { Q_EMIT writeRequested(text, service, id); }
    Q_SCRIPTABLE void OpenMenu(const QString &menu);
    Q_SCRIPTABLE void FocusDock() { if (!m_confirm.isEmpty()) return; CloseAll(); Q_EMIT dockFocusRequested(); }   // Ctrl+F3; again = back to the app
    Q_SCRIPTABLE void FocusMenuBar();   // Ctrl+F2; again = back to the app
    Q_SCRIPTABLE void OpenMenuAt(int index) { Q_EMIT menuAtRequested(index); }  // 0 = Apple menu (tests, keyboard Ctrl+F2)

Q_SIGNALS:
    void voiceOverKey();   // Cmd+F5
    void speakKey();       // Opt+Esc, only while Read & Speak is on
    void glassOffChanged();
    void desktopRevealedChanged();
    void controlCenterEditRequested();
    void openStackChanged();
    // a stack option chosen in its Dock menu (key: sort|display|view)
    void stackAction(const QString &id, const QString &key, const QString &value);
    void spotlightOpenChanged();
    void spotlightQueryChanged();
    void appsCategoryChanged();
    void controlCenterOpenChanged();
    void notificationCenterOpenChanged();
    void hudChanged();
    void menuStepRequested(int delta);
    void screenshotRequested(int kind);   // 3 = screen, 4 = area (Cmd+Shift+3/4)
    void launchRequested(const QString &appId);   // Cmd+Shift+5 (Screenshot toolbar): QML launches with a token
    void forceQuitRequested();                     // Opt+Cmd+Esc, Apple menu > Force Quit…
    void menuDragged(qreal x, qreal y, bool released);   // dragMenu()
    void switcherAppKey(const QString &key);       // Cmd+Q / Cmd+H while Cmd+Tab is open: act on the selected app
    void dockMenuRequested(const QString &appId);
    void dockFocusRequested();
    void stackRequested(const QString &id);
    void switcherChanged();
    void thumbnailUsed();   // something was chosen from the screenshot thumbnail's menu: it goes away
    void appsOpenChanged();
    void appsGestureChanged();
    void switcherCommitted(int index);   // QML maps the index to an app and activates it
    void menuAtRequested(int index);
    void menuBarFocusRequested();       // before menuAtRequested: a full-screen app's hidden bar slides in
    void menuBarFocusedChanged();
    // Media keys (registered with KGlobalAccel; QML applies them to SystemStatus and shows the HUD)
    void mediaKey(const QString &key);
    void openMenuChanged();
    void confirmSessionChanged();
    void reopenWindowsChanged();
    void trashChanged();
    void menuXChanged();
    void activeAppChanged();
    void darkChanged();
    void jarvisRequested(const QString &question);
    void voiceKey(bool pressed);
    void writeRequested(const QString &text, const QString &service, const QString &id);   // the last two: WriteForField
    void emojiRequested();   // Ctrl+Cmd+Space

private Q_SLOTS:
    void onGlassQualityChanged(int quality);
    void onDesktopRevealedChanged(bool revealed);
    void onShellGesture(const QString &kind, double progress, bool ended);

private:
    bool m_appsTracking = false;
    qreal m_appsProgress = 0;
    QString m_appsGestureRole;                 // "open" | "close" | "" while a pinch/spread runs
    QList<QPair<qint64, qreal>> m_appsSamples; // [ms, progress] of the last 80 ms (release velocity)
    QElapsedTimer m_gestureClock;
    void watchGlass();
    void setGlassQuality(int q);
    bool m_glassOff = qEnvironmentVariableIsSet("SHELF_SAFE_MODE");   // no effect there that could say so
    QString m_keyboardApp;
    bool m_keydAppsMissing = false;
    int m_keydAppsErrors = 0;
    bool m_desktopRevealed = false;
    class QAction *m_speakKey = nullptr;
    bool m_speakKeyOn = false;
    void registerShortcuts();
    bool m_menuFocus = false;
    bool m_spotlight = false;
    class QAction *m_voiceAction = nullptr;   // Opt+Space (press/release via KGlobalAccel)
    bool m_cc = false;
    bool m_nc = false;
    bool m_switcher = false;
    bool m_apps = false;
    QString m_appsCategory;
    int m_switcherIndex = 0;
    QString m_hudKind;
    qreal m_hudValue = 0;
    int m_hudSerial = 0;
    bool m_dark = false;
    QString m_query;
    QString m_menu;
    qreal m_menuX = 0;
    QString m_confirm;
    QString m_sleepWarning;
    int m_sessionAsked = 0;   // counts sessionAction()
    bool m_reopenWindows = true;
    static bool readReopenWindows();
    static void writeReopenWindows(bool on);
    bool m_trashFull = false;
    void watchTrash();
    void updateTrash();
    QVariantList m_contextItems;
    QPointF m_contextPos;
    QString m_openStack;
    QPointF m_stackAnchor;
    bool m_contextUp = false;
    QString m_contextSide;
    bool m_menuKeepsNc = false;   // the open context menu belongs to Notification Center: don't close NC for it
    QString m_app = QStringLiteral("Finder");
};

// Live system status for the menu bar and Control Center. Reads sysfs / nmcli / wpctl; every setter is a
// direct user action (toggle/slider), never automatic.
class SystemStatus : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY changed)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY changed)
    Q_PROPERTY(bool charging READ charging NOTIFY changed)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY changed)
    Q_PROPERTY(QString wifiSsid READ wifiSsid NOTIFY changed)
    Q_PROPERTY(bool ethernet READ ethernet NOTIFY changed)
    Q_PROPERTY(bool bluetoothOn READ bluetoothOn NOTIFY changed)
    // false: no adapter, or bluetoothd (bluetooth.service) isn't running -> "Not Available", no toggle
    Q_PROPERTY(bool bluetoothAvailable READ bluetoothAvailable NOTIFY changed)
    // false: NetworkManager reports no Wi-Fi device (or isn't running)
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    // Control Center's controls for hardware that isn't there: "wifi", "bluetooth", "display" (its brightness)
    Q_PROPERTY(QStringList absent READ absent NOTIFY changed)
    Q_PROPERTY(bool hasTouchpad READ hasTouchpad NOTIFY changed)
    Q_PROPERTY(qreal volume READ volume NOTIFY changed)
    Q_PROPERTY(qreal brightness READ brightness NOTIFY changed)
    Q_PROPERTY(bool canDim READ canDim NOTIFY changed)   // a display or backlight whose brightness can be set
    Q_PROPERTY(bool hasKeyLight READ hasKeyLight NOTIFY keyLightChanged)   // lights under the keys
    Q_PROPERTY(qreal keyLight READ keyLight NOTIFY keyLightChanged)        // 0..1, in the few steps the keyboard has

public:
    explicit SystemStatus(QObject *parent = nullptr);
    bool hasBattery() const { return m_batteryPresent; }
    int batteryPercent() const { return m_battery; }
    bool charging() const { return m_charging; }
    bool wifiEnabled() const { return m_wifiOn; }
    QString wifiSsid() const { return m_ssid; }
    bool ethernet() const { return m_ethernet; }
    bool bluetoothOn() const { return m_bt; }
    bool bluetoothAvailable() const { return m_btAvailable; }
    bool wifiAvailable() const { return m_wifiAvailable; }
    QStringList absent() const;
    bool hasTouchpad() const { return m_hasTouchpad; }
    qreal volume() const { return m_volume; }
    qreal brightness() const { return m_brightness; }
    bool canDim() const { return m_demo || !m_dimOutputs.isEmpty() || m_backlight; }

    Q_INVOKABLE void setWifiEnabled(bool on);
    // --demo (screenshots, no NetworkManager): seed a connected Wi-Fi once; toggles then behave normally and
    // refresh() leaves the radio alone (no nmcli to ask).
    Q_INVOKABLE void applyDemo();
    Q_INVOKABLE void setBluetoothOn(bool on);
    Q_INVOKABLE void setVolume(qreal v);
    Q_INVOKABLE void setBrightness(qreal v);
    bool hasKeyLight() const { return !m_keyLights.isEmpty(); }
    qreal keyLight() const { return m_keyLights.isEmpty() ? 0 : qreal(m_keyLights[0].level) / m_keyLights[0].max; }
    Q_INVOKABLE void setKeyLight(qreal v);
    Q_INVOKABLE void refresh();
    // While Control Center is open its values are re-read every few seconds; otherwise only when NetworkManager or
    // BlueZ report a change (nothing in the menu bar shows the volume).
    Q_INVOKABLE void setWatched(bool on);
    // Volume keys: one step up/down (0 = mute on/off) from the volume the sink has now, then volumeStepped()
    Q_INVOKABLE void stepVolume(qreal delta);

Q_SIGNALS:
    void changed();
    void volumeStepped();
    void keyLightChanged();

public:
    // after the computer slept: another network, another battery level, perhaps another monitor to dim
    void woke()
    {
        readBattery();
        refreshSoon();
        probeBrightness();
    }

private Q_SLOTS:
    void refreshSoon() { m_soon.start(); }

private:
    void readBattery();
    void readKeyLight();
    QList<Hardware::KeyLight> m_keyLights;
    void readVolume(std::function<void()> then = nullptr);
    void watchServices();
    // done: its output, if it succeeded; then: always, once it is over (or can't be started)
    void runAsync(const QString &program, const QStringList &args, std::function<void(const QString &)> done,
                  std::function<void()> then = nullptr);
    QTimer m_timer;
    QTimer m_soon;   // one refresh per burst of change signals
    QElapsedTimer m_volumeRead;
    QList<qreal> m_volumeSteps;   // keys pressed while the volume is being read
    QSet<QString> m_running;   // command lines of polls still running (runAsync)
    bool m_batteryPresent = false, m_charging = false, m_wifiOn = false, m_ethernet = false, m_bt = false;
    bool m_btAvailable = true, m_wifiAvailable = true;   // until the first poll says otherwise
    bool m_hasWifi = true, m_hasBluetooth = true, m_hasTouchpad = false;   // in the computer, usable or not
    int m_battery = 0;
    QString m_ssid;
    bool m_demo = false;
    qreal m_volume = 0.5, m_brightness = 0.7;
    // brightness backend (Brightness:: in brightness.h): KWin outputs, else a backlight, probed once at start
    void probeBrightness();
    void applyBrightness();
    QStringList m_dimOutputs;
    bool m_backlight = false;
    QTimer m_dimApply;   // one kscreen-doctor run per burst of slider moves
};
