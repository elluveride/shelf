#pragma once
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include "inifile.h"
#include <QStringList>
#include <QTime>
#include <QTimer>
#include <QVariantMap>

// Persistent shell preferences (~/.config/shelf/shell.conf). Small, explicit properties. System Settings
// (shelf-settings) compiles this same class and edits the same file: every write syncs at once, and each instance
// watches the file, so a change made in one process reaches the others live (changed() / dockPinsChanged()).
class ShellSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList dockPins READ dockPins WRITE setDockPins NOTIFY dockPinsChanged)
    Q_PROPERTY(bool dockMagnification READ dockMagnification WRITE setDockMagnification NOTIFY changed)
    // Dock icon size and magnified size in pt; 0 = the token default (Tokens.dockIconSize / dockMagnifiedMax)
    Q_PROPERTY(int dockSize READ dockSize WRITE setDockSize NOTIFY changed)
    Q_PROPERTY(int dockMagnifiedSize READ dockMagnifiedSize WRITE setDockMagnifiedSize NOTIFY changed)
    // a chevron for the status items that don't fit; off = they are just hidden, as in Golden Gate
    Q_PROPERTY(bool menuBarChevron READ menuBarChevron WRITE setMenuBarChevron NOTIFY changed)
    // Automatically hide and show the menu bar: "always", "desktop", "fullscreen" (the default: only over full-screen apps)
    // or "never". With "desktop" and "never" full-screen windows begin under the bar.
    Q_PROPERTY(QString menuBarAutohide READ menuBarAutohide WRITE setMenuBarAutohide NOTIFY changed)
    Q_PROPERTY(bool menuBarBackground READ menuBarBackground WRITE setMenuBarBackground NOTIFY changed)
    // Settings > Menu Bar > "Recent documents, applications, and servers": items per Apple menu > Recent Items
    // section (None = 0, 5, 10, 15, 20, 30, 50; macOS default 10)
    Q_PROPERTY(int recentItemsCount READ recentItemsCount WRITE setRecentItemsCount NOTIFY changed)
    Q_PROPERTY(bool batteryPercentage READ batteryPercentage WRITE setBatteryPercentage NOTIFY changed)
    // Settings > Menu Bar > Clock Options…: the date, the day of the week, AM/PM and the seconds in the menu bar.
    // clock24h (also General > Date & Time) holds for the shell's other times as well.
    Q_PROPERTY(bool clock24h READ clock24h WRITE setClock24h NOTIFY changed)
    Q_PROPERTY(bool clockDate READ clockDate WRITE setClockDate NOTIFY changed)
    Q_PROPERTY(bool clockDay READ clockDay WRITE setClockDay NOTIFY changed)
    Q_PROPERTY(bool clockAmPm READ clockAmPm WRITE setClockAmPm NOTIFY changed)
    Q_PROPERTY(bool clockSeconds READ clockSeconds WRITE setClockSeconds NOTIFY changed)
    // "dark" (Shelf's default), "light", or "auto" (Light by day, Dark at night; see darkAt)
    Q_PROPERTY(QString appearance READ appearance WRITE setAppearance NOTIFY changed)
    // The appearance in effect right now (resolves "auto")
    Q_PROPERTY(bool darkNow READ darkNow NOTIFY changed)
    // System Settings > Appearance > Icon & widget style, as on macOS 26+: "default" (Apple's default: normal
    // icons in both appearances), "dark-auto" (dark icons when the appearance is Dark), "dark-always"
    Q_PROPERTY(QString iconStyle READ iconStyle WRITE setIconStyle NOTIFY changed)   // default, or dark-, clear- or tinted- and a mode
    Q_PROPERTY(QString iconMode READ iconMode NOTIFY changed)                        // light, dark, auto (with the appearance)
    Q_PROPERTY(QString iconSet READ iconSet WRITE setIconSet NOTIFY changed)         // an installed icon theme ("" = Shelf's own)
    // Theme colour: "multicolor" (macOS default: apps choose; Shelf surfaces use blue) or a Tokens.accentPresets key
    Q_PROPERTY(QString accentColor READ accentColor WRITE setAccentColor NOTIFY changed)
    // Text highlight and folder color: an accent's name, "" = Automatic. Folders are drawn by ShelfKit's icons.cpp, which reads the key itself
    Q_PROPERTY(QString highlightColor READ highlightColor WRITE setHighlightColor NOTIFY changed)
    Q_PROPERTY(QString folderColor READ folderColor WRITE setFolderColor NOTIFY changed)
    // Font and Fixed-width font: a family's name, "" = SF Pro and SF Mono. Everybody reads the keys through shelfkit/src/uifont.h
    Q_PROPERTY(QString font READ font WRITE setFont NOTIFY changed)
    Q_PROPERTY(QString fontFixed READ fontFixed WRITE setFontFixed NOTIFY changed)
    // Show scroll bars: "auto" (always there with a mouse, while scrolling with only a touchpad) | "scrolling" | "always";
    // Click in the scroll bar to: "page" | "spot". Every app follows the file itself (shelfkit/src/scrollcore.h)
    Q_PROPERTY(QString scrollBars READ scrollBars WRITE setScrollBars NOTIFY changed)
    Q_PROPERTY(QString appsView READ appsView WRITE setAppsView NOTIFY changed)   // the Apps view: grid | list
    Q_PROPERTY(QString scrollClick READ scrollClick WRITE setScrollClick NOTIFY changed)
    // Liquid Glass slider (0 = clear .. 1 = tinted); -1 = never set (keep Tokens' default)
    Q_PROPERTY(qreal glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY changed)
    // Desktop picture: an asset-pack wallpaper set name (AssetPaths.wallpapers()), and which frame of a dynamic
    // set to show: "auto" (follow the appearance), "light" or "dark"
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY changed)
    Q_PROPERTY(QString wallpaperVariant READ wallpaperVariant WRITE setWallpaperVariant NOTIFY changed)
    // Show on all Spaces. Off: each Space keeps its own (spaceWallpapers: KWin's id of the Space -> set name); one without has `wallpaper`
    Q_PROPERTY(bool wallpaperOnAllSpaces READ wallpaperOnAllSpaces WRITE setWallpaperOnAllSpaces NOTIFY changed)
    Q_PROPERTY(QVariantMap spaceWallpapers READ spaceWallpapers NOTIFY changed)
    // How a Wallpaper Engine wallpaper plays (livewallpaper.h): frames per second, its own sound, moving to what plays
    Q_PROPERTY(int engineFps READ engineFps WRITE setEngineFps NOTIFY changed)
    Q_PROPERTY(bool engineSound READ engineSound WRITE setEngineSound NOTIFY changed)
    Q_PROPERTY(bool engineReacts READ engineReacts WRITE setEngineReacts NOTIFY changed)
    // Desktop & Dock > Click wallpaper to reveal desktop: "always" | "stage" (Only in Stage Manager, the macOS
    // default; Shelf has no Stage Manager, so a click never reveals then)
    Q_PROPERTY(QString clickWallpaperReveal READ clickWallpaperReveal WRITE setClickWallpaperReveal NOTIFY changed)
    // Desktop & Dock > Hot Corners: corner ("topLeft" | "topRight" | "bottomLeft" | "bottomRight") -> action
    // ("" | "mission-control" | "app-windows" | "desktop" | "notification-center" | "apps" | "screen-saver" | "lock"); shelf-glass
    // (kwin/effects/glass/hotcorners.h) reads the same keys and runs them
    Q_PROPERTY(QVariantMap hotCorners READ hotCorners NOTIFY changed)
    Q_PROPERTY(bool lockScreenClockVisible READ lockScreenClockVisible WRITE setLockScreenClockVisible NOTIFY changed)
    Q_PROPERTY(QString lockScreenClockWeight READ lockScreenClockWeight WRITE setLockScreenClockWeight NOTIFY changed)
    Q_PROPERTY(bool lockScreenMessageEnabled READ lockScreenMessageEnabled WRITE setLockScreenMessageEnabled NOTIFY changed)
    Q_PROPERTY(QString lockScreenMessage READ lockScreenMessage WRITE setLockScreenMessage NOTIFY changed)
    // Settings > Wallpaper > Screen Saver, read by the lock screen (themes/lockscreen/.../saver) and shelf-glass's saverfade.
    // When it starts and when it needs a password is kscreenlocker's (Power backend). Displays: "all" | "main" (the others
    // stay black). Wallpaper: a set's name, "" = the desktop's. Variant: "desktop" (what the desktop shows) | "light" |
    // "dark" | "time" (light by day, dark at night)
    Q_PROPERTY(bool screenSaverEnabled READ screenSaverEnabled WRITE setScreenSaverEnabled NOTIFY changed)
    Q_PROPERTY(bool screenSaverClock READ screenSaverClock WRITE setScreenSaverClock NOTIFY changed)
    Q_PROPERTY(QString screenSaverDisplays READ screenSaverDisplays WRITE setScreenSaverDisplays NOTIFY changed)
    Q_PROPERTY(QString screenSaverWallpaper READ screenSaverWallpaper WRITE setScreenSaverWallpaper NOTIFY changed)
    Q_PROPERTY(QString screenSaverVariant READ screenSaverVariant WRITE setScreenSaverVariant NOTIFY changed)
    // Settings > Accessibility > Display / Motion: bound to Tokens.reduceMotion / reduceTransparency /
    // increaseContrast by the shell and every Shelf QML app (Increase contrast also implies reduced transparency)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY changed)
    // Auto-play animated images: Quick Look and Preview read the key themselves (apps/common/animation.h); not while reduceMotion is on
    Q_PROPERTY(bool autoPlayImages READ autoPlayImages WRITE setAutoPlayImages NOTIFY changed)
    // VoiceOver (Orca), Read & Speak (speech-dispatcher): the shell runs both (speech.h)
    Q_PROPERTY(bool voiceOver READ voiceOver WRITE setVoiceOver NOTIFY changed)
    Q_PROPERTY(bool speakSelection READ speakSelection WRITE setSpeakSelection NOTIFY changed)
    Q_PROPERTY(int speechRate READ speechRate WRITE setSpeechRate NOTIFY changed)         // -100 to 100, 0 = the voice's own
    // Zoom > Hover Text: the text under the pointer, large, while Command is held (hovertext.h); its size in pt
    Q_PROPERTY(bool hoverText READ hoverText WRITE setHoverText NOTIFY changed)
    Q_PROPERTY(int hoverTextSize READ hoverTextSize WRITE setHoverTextSize NOTIFY changed)
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency WRITE setReduceTransparency NOTIFY changed)
    // No blur is drawn (glass quality Off, by choice or because the processor draws). Not a setting: the shell keeps it here for the
    // apps, whose glass would be see-through without it
    Q_PROPERTY(bool flatGlass READ flatGlass WRITE setFlatGlass NOTIFY changed)
    // Controls and panes for hardware this computer doesn't have are left out instead of saying "Not Available". shelf-firstrun
    // sets it for new accounts; whoever used Shelf before keeps the layout they know
    Q_PROPERTY(bool onlyPresent READ onlyPresent NOTIFY changed)
    // what Tokens.reduceTransparency is bound to everywhere: any of the reasons for solid surfaces
    Q_PROPERTY(bool solidSurfaces READ solidSurfaces NOTIFY changed)
    Q_PROPERTY(bool differentiateWithoutColor READ differentiateWithoutColor WRITE setDifferentiateWithoutColor NOTIFY changed)
    Q_PROPERTY(bool increaseContrast READ increaseContrast WRITE setIncreaseContrast NOTIFY changed)
    // Settings > Focus: manual Do Not Disturb plus an optional daily schedule ("HH:mm", may wrap midnight).
    // doNotDisturbActive = what the notification server obeys right now.
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY changed)
    Q_PROPERTY(bool focusScheduleEnabled READ focusScheduleEnabled WRITE setFocusScheduleEnabled NOTIFY changed)
    Q_PROPERTY(QString focusScheduleFrom READ focusScheduleFrom WRITE setFocusScheduleFrom NOTIFY changed)
    Q_PROPERTY(QString focusScheduleTo READ focusScheduleTo WRITE setFocusScheduleTo NOTIFY changed)
    Q_PROPERTY(bool doNotDisturbActive READ doNotDisturbActive NOTIFY changed)
    // Custom Focus modes (Settings > Focus > Add Focus…), stored under FocusModes/<id>/; Do Not Disturb is the built-in
    // mode "dnd" and keeps its own Focus/ keys. One mode is on at a time: the one turned on by hand (Focus/active or
    // Focus/doNotDisturb), else the first whose schedule is running. focusModes: the custom ones, each a focusMode().
    Q_PROPERTY(QVariantList focusModes READ focusModes NOTIFY changed)
    Q_PROPERTY(QString activeFocusId READ activeFocusId NOTIFY changed)   // "" = no Focus
    Q_PROPERTY(QVariantMap activeFocus READ activeFocus NOTIFY changed)   // focusMode(activeFocusId), {} = no Focus
    Q_PROPERTY(QStringList focusAllowedApps READ focusAllowedApps NOTIFY changed)   // let through by the active mode
    // Settings > Menu Bar > Menu Bar Controls: status items the user unticked (battery, wifi, spotlight, focus, jarvis)
    Q_PROPERTY(QStringList menuBarHidden READ menuBarHidden NOTIFY changed)
    // left to right, as arranged with Cmd+drag (shell/menubar/BarOrder.js); empty = the usual order
    Q_PROPERTY(QStringList menuBarOrder READ menuBarOrder WRITE setMenuBarOrder NOTIFY changed)
    // Settings > Menu Bar: "Show suggestions in Control Gallery"
    Q_PROPERTY(bool controlGallerySuggestions READ controlGallerySuggestions WRITE setControlGallerySuggestions NOTIFY changed)
    // Settings > Spotlight > Results: result kinds switched off (apps, calculator, jarvis)
    Q_PROPERTY(QStringList spotlightDisabled READ spotlightDisabled NOTIFY changed)
    // Settings > Sound > Sound Effects. alertSound: one of alertSounds() (an asset-pack sound id), or "" = Shelf's own
    // notification sound. alertVolume scales every alert and UI sound; soundEffectsDevice is a PipeWire/Pulse sink
    // name ("" = the selected output device). The shell turns these into a player command via soundPlan().
    Q_PROPERTY(QString alertSound READ alertSound WRITE setAlertSound NOTIFY changed)
    Q_PROPERTY(qreal alertVolume READ alertVolume WRITE setAlertVolume NOTIFY changed)
    Q_PROPERTY(QString soundEffectsDevice READ soundEffectsDevice WRITE setSoundEffectsDevice NOTIFY changed)
    Q_PROPERTY(bool startupSound READ startupSound WRITE setStartupSound NOTIFY changed)
    Q_PROPERTY(bool uiSounds READ uiSounds WRITE setUiSounds NOTIFY changed)
    Q_PROPERTY(bool volumeFeedback READ volumeFeedback WRITE setVolumeFeedback NOTIFY changed)
    // Settings > Desktop & Dock: running-app dots and the launch bounce
    // Settings > Desktop & Dock > Show items: On Desktop (the files in ~/Desktop, shell/desktop/DesktopIcons.qml)
    Q_PROPERTY(bool desktopItems READ desktopItems WRITE setDesktopItems NOTIFY changed)
    Q_PROPERTY(bool dockIndicators READ dockIndicators WRITE setDockIndicators NOTIFY changed)
    Q_PROPERTY(bool dockLaunchAnimation READ dockLaunchAnimation WRITE setDockLaunchAnimation NOTIFY changed)
    // Settings > Desktop & Dock: "bottom" (default) | "left" | "right"; auto-hide; minimized windows fold into the
    // app's icon instead of getting their own tile; the recent-apps section (on by default, as on macOS) and its
    // persisted list of recently launched unpinned apps (launch order, oldest first; see DockLayout)
    Q_PROPERTY(QString dockPosition READ dockPosition WRITE setDockPosition NOTIFY changed)
    Q_PROPERTY(bool dockAutohide READ dockAutohide WRITE setDockAutohide NOTIFY changed)
    Q_PROPERTY(bool dockMinimizeToApp READ dockMinimizeToApp WRITE setDockMinimizeToApp NOTIFY changed)
    Q_PROPERTY(bool dockShowRecents READ dockShowRecents WRITE setDockShowRecents NOTIFY changed)
    Q_PROPERTY(QStringList dockRecents READ dockRecents WRITE setDockRecents NOTIFY changed)
    // Settings > Notifications. Previews: "always" | "unlocked" | "never" (banners and Notification Center show
    // only the title for "never"). notificationApps: every app that has notified ({key, name, icon, allow, style,
    // sound, center, previews, badges}), recorded by the shell's notification server; per-app options are honoured there.
    Q_PROPERTY(QString notificationPreviews READ notificationPreviews WRITE setNotificationPreviews NOTIFY changed)
    // "Show Notifications: when screen is locked" (lockfeed.h); "unlocked" previews show only the app there
    Q_PROPERTY(bool notificationsWhenLocked READ notificationsWhenLocked WRITE setNotificationsWhenLocked NOTIFY changed)
    // "when display is sleeping" (displaywake.h); off: it stays dark, they wait in Notification Center
    Q_PROPERTY(bool notificationsWhenAsleep READ notificationsWhenAsleep WRITE setNotificationsWhenAsleep NOTIFY changed)
    // "when mirroring or sharing the display" (screenshare.h). On, unlike a Mac's: nobody has asked for less yet
    Q_PROPERTY(bool notificationsWhenSharing READ notificationsWhenSharing WRITE setNotificationsWhenSharing NOTIFY changed)
    // The service behind Music (musicservice.h): youtube, spotify, apple or none. Without the key: YouTube Music, what everybody had
    // before there was a choice. shelf-firstrun writes "ask" for a new account, and the Setup Assistant asks only then.
    Q_PROPERTY(QString musicService READ musicService WRITE setMusicService NOTIFY changed)
    Q_PROPERTY(bool musicServiceOpen READ musicServiceOpen NOTIFY changed)   // not chosen yet
    // Music > Notifications "When song changes" (songbanner.h); off until he turns it on
    Q_PROPERTY(QString miniPlayerPlace READ miniPlayerPlace WRITE setMiniPlayerPlace NOTIFY changed)   // "<screen> <x> <y>", "" = never moved
    Q_PROPERTY(bool songBanners READ songBanners WRITE setSongBanners NOTIFY changed)
    Q_PROPERTY(QVariantList notificationApps READ notificationApps NOTIFY notificationAppsChanged)

public:
    explicit ShellSettings(QObject *parent);
    // tests point it at a temp file
    ShellSettings(const QString &file, QObject *parent);
    static ShellSettings *create(QQmlEngine *, QJSEngine *);

    static QStringList defaultPins();
    // Auto appearance: Dark from 19:00 to 07:00 (macOS uses sunset/sunrise; Shelf has no location service)
    static bool darkAt(const QString &mode, QTime time);

    QStringList dockPins() const;
    void setDockPins(const QStringList &pins);
    Q_INVOKABLE void pin(const QString &appId, int index = -1);
    Q_INVOKABLE void unpin(const QString &appId);
    Q_INVOKABLE void movePin(const QString &appId, int toIndex);
    Q_INVOKABLE bool isPinned(const QString &appId) const { return dockPins().contains(appId); }

    bool dockMagnification() const;
    void setDockMagnification(bool on);
    int dockSize() const;
    void setDockSize(int pt);
    int dockMagnifiedSize() const;
    void setDockMagnifiedSize(int pt);
    QString menuBarAutohide() const;
    void setMenuBarAutohide(const QString &when);
    bool menuBarBackground() const;
    bool menuBarChevron() const;
    void setMenuBarChevron(bool on);
    int recentItemsCount() const;
    void setRecentItemsCount(int n);
    bool batteryPercentage() const;
    void setBatteryPercentage(bool on);
    void setMenuBarBackground(bool on);
    bool clock24h() const;
    void setClock24h(bool on);
    bool clockDate() const;
    void setClockDate(bool on);
    bool clockDay() const;
    void setClockDay(bool on);
    bool clockAmPm() const;
    void setClockAmPm(bool on);
    bool clockSeconds() const;
    void setClockSeconds(bool on);
    QString appearance() const;
    void setAppearance(const QString &mode);
    bool darkNow() const { return darkAt(appearance(), QTime::currentTime()); }
    QString iconStyle() const;
    QString iconMode() const;
    QString iconSet() const;
    void setIconSet(const QString &theme);
    void setIconStyle(const QString &style);
    QString accentColor() const;
    QString highlightColor() const;
    void setHighlightColor(const QString &name);
    QString folderColor() const;
    QString font() const;
    void setFont(const QString &family);
    QString fontFixed() const;
    void setFontFixed(const QString &family);
    void setFolderColor(const QString &name);
    void setAccentColor(const QString &name);
    QString scrollBars() const;
    void setScrollBars(const QString &when);
    QString appsView() const;
    void setAppsView(const QString &view);
    QString scrollClick() const;
    void setScrollClick(const QString &what);
    qreal glassOpacity() const;
    void setGlassOpacity(qreal v);
    QString wallpaper() const;
    void setWallpaper(const QString &name);
    bool wallpaperOnAllSpaces() const;
    void setWallpaperOnAllSpaces(bool on);
    QVariantMap spaceWallpapers() const;
    Q_INVOKABLE void setSpaceWallpaper(const QString &space, const QString &name);   // "" = like the others
    QString wallpaperVariant() const;
    void setWallpaperVariant(const QString &v);
    int engineFps() const;
    void setEngineFps(int fps);
    bool engineSound() const;
    void setEngineSound(bool on);
    bool engineReacts() const;
    void setEngineReacts(bool on);
    QString clickWallpaperReveal() const;
    void setClickWallpaperReveal(const QString &v);
    QVariantMap hotCorners() const;
    Q_INVOKABLE void setHotCorner(const QString &corner, const QString &action);
    bool lockScreenClockVisible() const;
    void setLockScreenClockVisible(bool visible);
    QString lockScreenClockWeight() const;
    void setLockScreenClockWeight(const QString &weight);
    bool lockScreenMessageEnabled() const;
    void setLockScreenMessageEnabled(bool enabled);
    QString lockScreenMessage() const;
    void setLockScreenMessage(const QString &message);
    bool screenSaverEnabled() const;
    void setScreenSaverEnabled(bool on);
    bool screenSaverClock() const;
    void setScreenSaverClock(bool on);
    QString screenSaverDisplays() const;
    void setScreenSaverDisplays(const QString &which);
    QString screenSaverWallpaper() const;
    void setScreenSaverWallpaper(const QString &name);
    QString screenSaverVariant() const;
    void setScreenSaverVariant(const QString &v);

    bool reduceMotion() const;
    void setReduceMotion(bool on);
    bool voiceOver() const;
    void setVoiceOver(bool on);
    bool speakSelection() const;
    void setSpeakSelection(bool on);
    int speechRate() const;
    void setSpeechRate(int rate);
    bool hoverText() const;
    void setHoverText(bool on);
    int hoverTextSize() const;
    void setHoverTextSize(int pt);
    bool autoPlayImages() const;
    void setAutoPlayImages(bool on);
    bool reduceTransparency() const;
    void setReduceTransparency(bool on);
    bool flatGlass() const;
    void setFlatGlass(bool on);
    bool onlyPresent() const;
    bool solidSurfaces() const { return flatGlass() || reduceTransparency() || increaseContrast(); }
    bool increaseContrast() const;
    bool differentiateWithoutColor() const;
    void setDifferentiateWithoutColor(bool on);
    void setIncreaseContrast(bool on);
    bool doNotDisturb() const;
    void setDoNotDisturb(bool on);
    bool focusScheduleEnabled() const;
    void setFocusScheduleEnabled(bool on);
    QString focusScheduleFrom() const;
    void setFocusScheduleFrom(const QString &hhmm);
    QString focusScheduleTo() const;
    void setFocusScheduleTo(const QString &hhmm);
    bool doNotDisturbActive() const;
    QVariantList focusModes() const;
    // {id, name, icon, color, apps: [{key, name}], scheduleEnabled, from, to, days: "1234567" (Monday = 1)}; {} = unknown
    Q_INVOKABLE QVariantMap focusMode(const QString &id) const;
    QString activeFocusId() const { return focusAt(QDateTime::currentDateTime()); }
    QString focusAt(const QDateTime &now) const;
    QVariantMap activeFocus() const { return focusMode(activeFocusId()); }
    QStringList focusAllowedApps() const;
    // Turns a mode on, or with "" every one off. Turning off a mode its schedule started keeps it off until that
    // stretch of the schedule is over, as on macOS; the next one starts it again.
    Q_INVOKABLE void setActiveFocus(const QString &id);
    Q_INVOKABLE QString addFocus(const QString &name, const QString &icon, const QString &color);   // its id; "" = no name
    // option: name, icon, color, scheduleEnabled, from, to ("HH:mm"), days (custom modes only)
    Q_INVOKABLE void setFocusOption(const QString &id, const QString &option, const QVariant &value);
    Q_INVOKABLE void removeFocus(const QString &id);
    Q_INVOKABLE void setFocusApp(const QString &id, const QString &key, const QString &name, bool allowed);   // "dnd" too
    // when the running stretch of a schedule ends; an invalid date = it isn't running. `days` counts the day it started
    static QDateTime scheduleEnd(const QString &from, const QString &to, const QString &days, const QDateTime &now);
    // is `time` inside the daily window [from, to)? Wraps midnight; from == to or a bad time = never
    static bool inSchedule(const QString &from, const QString &to, QTime time);
    QStringList menuBarHidden() const;
    Q_INVOKABLE bool menuBarShows(const QString &id) const { return !menuBarHidden().contains(id); }
    Q_INVOKABLE void setMenuBarShown(const QString &id, bool shown);
    QStringList menuBarOrder() const;
    void setMenuBarOrder(const QStringList &ids);
    bool controlGallerySuggestions() const;
    void setControlGallerySuggestions(bool on);
    QStringList spotlightDisabled() const;
    Q_INVOKABLE void setSpotlightResultsShown(const QString &id, bool shown);

    // ---- Sound
    Q_INVOKABLE static QStringList alertSounds();   // macOS's alert sounds, as asset-pack ids (shelf-<id>.oga), or Shelf's own
    QString alertSound() const;
    void setAlertSound(const QString &id);
    qreal alertVolume() const;
    void setAlertVolume(qreal v);
    QString soundEffectsDevice() const;
    void setSoundEffectsDevice(const QString &sink);
    bool startupSound() const;
    void setStartupSound(bool on);
    bool uiSounds() const;
    void setUiSounds(bool on);
    bool volumeFeedback() const;
    void setVolumeFeedback(bool on);
    // What to play for a shell sound id (or an absolute file from a notification's sound-file hint):
    // {play: bool, id: sound id or file, volume: 0..1, device: sink or ""}. Categories: notification/alert (alert
    // sound + alert volume), volume-tick (volumeFeedback), login (startupSound), everything else is a UI sound.
    Q_INVOKABLE QVariantMap soundPlan(const QString &id) const;
    // argv for pw-play / paplay playing `file` at `volume` on `device` ("" = default)
    static QStringList playerArguments(const QString &player, const QString &file, qreal volume, const QString &device);

    // ---- Dock
    bool desktopItems() const;
    void setDesktopItems(bool on);
    bool dockIndicators() const;
    void setDockIndicators(bool on);
    bool dockLaunchAnimation() const;
    void setDockLaunchAnimation(bool on);
    QString dockPosition() const;
    void setDockPosition(const QString &edge);
    bool dockAutohide() const;
    void setDockAutohide(bool on);
    bool dockMinimizeToApp() const;
    void setDockMinimizeToApp(bool on);
    bool dockShowRecents() const;
    void setDockShowRecents(bool on);
    QStringList dockRecents() const;
    void setDockRecents(const QStringList &ids);

    // ---- Notifications
    QString notificationPreviews() const;
    void setNotificationPreviews(const QString &mode);
    bool notificationsWhenLocked() const;
    bool notificationsWhenAsleep() const;
    void setNotificationsWhenAsleep(bool on);
    bool notificationsWhenSharing() const;
    void setNotificationsWhenSharing(bool on);
    void setNotificationsWhenLocked(bool on);
    QString musicService() const;
    void setMusicService(const QString &service);
    bool musicServiceOpen() const;
    bool songBanners() const;
    void setSongBanners(bool on);
    QString miniPlayerPlace() const;
    void setMiniPlayerPlace(const QString &place);
    QVariantList notificationApps() const;
    // the shell records each app that notifies; returns true when the list changed (new app, new name/icon)
    Q_INVOKABLE bool noteNotificationApp(const QString &key, const QString &name, const QString &icon);
    // option: allow (bool), style ("banners" | "alerts" | "none"), sound (bool), center (bool), previews (bool)
    Q_INVOKABLE void setNotificationAppOption(const QString &key, const QString &option, const QVariant &value);
    Q_INVOKABLE void forgetNotificationApp(const QString &key);
    // the effective options for one app (defaults for an unknown one)
    Q_INVOKABLE QVariantMap notificationPolicy(const QString &key) const;
    // "org.kde.dolphin" / "Firefox" -> a QSettings-safe key (no '/' or '\\')
    static QString notificationAppKey(const QString &raw);

    // Re-reads the file (another process wrote it); emits changed()/dockPinsChanged() only if something differs.
    Q_INVOKABLE void reload();
    void checkSchedules();   // what the appearance "auto" and the Focus schedule say now

Q_SIGNALS:
    void dockPinsChanged();
    void changed();
    void notificationAppsChanged();

private:
    void put(const QString &key, const QVariant &value);
    QVariantMap snapshot() const;
    void watch();
    void updateAutoTimer();
    IniFile m_s;
    QFileSystemWatcher m_watch;
    QTimer m_debounce;
    QTimer m_autoTimer;   // re-evaluates darkNow (appearance "auto") and the Focus schedule every minute
    bool m_lastDark = true;
    QString m_lastFocus;
    void putAll(const QVariantMap &values);
    bool anyFocusSchedule() const;
    QStringList focusIds() const;
    void putList(const QString &key, const QString &id, bool remove);
    QVariantMap m_snapshot;
};
