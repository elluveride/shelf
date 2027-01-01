import QtQuick
import QtQml
import QtQuick.Window
import ShelfKit
import ShelfShell

// Root of shelf-shell: per-screen desktop, menu bar and Dock; single popups.
QtObject {
    id: shell

    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellState.dark }
    property Binding darkIconsBinding: Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconMode === "dark" || (ShellSettings.iconMode === "auto" && ShellState.dark)
    }
    // System Settings > Appearance: theme colour (Multicolor = apps choose; Shelf's own surfaces use blue) and the
    // Liquid Glass slider (unset = the token default)
    property Binding accentBinding: Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    property Binding highlightBinding: Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }
    // No blur from shelf-glass (quality Off): glass tints would sit over sharp window content, so use the
    // Reduce Transparency fills (macOS does the same when it can't blur)
    // Settings > Accessibility: Reduce transparency (Increase contrast implies it, as on macOS), Reduce motion
    property Binding reduceTransparencyBinding: Binding {
        target: Tokens; property: "reduceTransparency"
        value: ShellState.glassOff || ShellSettings.reduceTransparency || ShellSettings.increaseContrast
    }
    property Binding reduceMotionBinding: Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    property Binding increaseContrastBinding: Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }
    // Settings > Focus / Control Center Focus: banners stay quiet while a Focus (by hand or by schedule) is on, except
    // those of the apps it allows
    property Binding dndBinding: Binding {
        target: NotificationsModel; property: "doNotDisturb"; value: ShellSettings.activeFocusId !== ""
    }
    property Binding focusAppsBinding: Binding {
        target: NotificationsModel; property: "focusAllowed"; value: ShellSettings.focusAllowedApps
    }
    property Binding notificationTimes: Binding { target: NotificationsModel; property: "clock24h"; value: ShellSettings.clock24h }
    // Settings > Spotlight > Clipboard off: nothing is kept
    property Binding clipboardBinding: Binding { target: ClipboardHistory; property: "enabled"; value: !ShellSettings.spotlightDisabled.includes("clipboard") }
    // Settings > Menu Bar > Clock Options… > seconds: the only thing that wakes the shell every second, and only then
    property Binding secondsBinding: Binding { target: SecondClock; property: "running"; value: ShellSettings.clockSeconds }
    property Binding glassBinding: Binding {
        target: Tokens; property: "glassOpacity"; when: ShellSettings.glassOpacity >= 0
        value: ShellSettings.glassOpacity
    }

    // Frontmost app -> menu bar name + global menu address (IDEA.md 5.1). No toplevel focused = Finder.
    readonly property var frontApp: AppsModel.windowApp(WindowTracker.activeAppId)
    property Binding activeAppBinding: Binding {
        target: ShellState; property: "activeApp"
        value: WindowTracker.activeAppId === "" ? "Finder"
               : (shell.frontApp.name || shell.prettyAppId(WindowTracker.activeAppId))
    }
    // The app the keyboard types into, for the per-app Cmd keys: Shelf's own keyboard surfaces use the plain layout.
    // They have a name of their own there, for the Emacs keys in Spotlight and the panels' fields (docs/typing.md).
    readonly property string keyboardApp: ShellState.spotlightOpen || ShellState.appsOpen || ShellState.controlCenterOpen
        || ShellState.notificationCenterOpen || ShellState.openMenu !== "" || EmojiPicker.open || WidgetsModel.configuring >= 0 ? "org.shelf.shell" : WindowTracker.activeAppId
    onKeyboardAppChanged: ShellState.setKeyboardApp(keyboardApp)
    function prettyAppId(id) {
        const last = id.split(".").pop()
        return last.charAt(0).toUpperCase() + last.slice(1)
    }
    // Edit Widgets on the desktop moves the windows out of the way (macOS); Done brings them back
    property Connections widgetEditing: Connections {
        target: WidgetsModel
        function onEditingChanged() { ShellState.setDesktopRevealed(WidgetsModel.editing && WidgetsModel.editPlace === "desktop") }
    }
    // windows out of the way = the desktop is frontmost (menu bar: Finder) until an app comes back
    property Connections desktopReveal: Connections {
        target: ShellState
        function onDesktopRevealedChanged() { if (ShellState.desktopRevealed) WindowTracker.focusDesktop() }
    }
    property Connections menuAddress: Connections {
        target: WindowTracker
        function onActiveChanged() { AppMenu.setAddress(WindowTracker.activeMenuService, WindowTracker.activeMenuPath) }
    }
    // System Settings > Wallpaper: the chosen set; dynamic sets show their light/dark frame per the appearance
    readonly property url wallpaper: (LiveWallpaper.stillRevision, AssetPaths.wallpaper(ShellSettings.wallpaper,
        ShellSettings.wallpaperVariant === "auto" ? Tokens.dark : ShellSettings.wallpaperVariant === "dark"))
    // Wallpaper > Show on all Spaces off: a picture per Space (SpacePicture), its own or else the common one
    property Binding watchSpaces: Binding { target: Spaces; property: "watching"; value: !ShellSettings.wallpaperOnAllSpaces }
    readonly property bool ownPictures: !ShellSettings.wallpaperOnAllSpaces && Spaces.ids.length > 0
    function pictureOf(space) {
        const own = ShellSettings.spaceWallpapers[space]
        return own ? AssetPaths.wallpaper(own, ShellSettings.wallpaperVariant === "auto" ? Tokens.dark : ShellSettings.wallpaperVariant === "dark") : wallpaper
    }
    function wallpaperOn(screenName) { return ownPictures ? pictureOf(Spaces.shown[screenName] || Spaces.current) : wallpaper }
    readonly property var spacePictures: { const o = {}; if (ownPictures) for (const id of Spaces.ids) o[id] = pictureOf(id); return o }
    onSpacePicturesChanged: ShellState.publishSpaces(spacePictures)
    onOwnPicturesChanged: { desktops.active = false; desktops.active = true }   // see-through or not, like liveShowing
    property Instantiator spaceScreens: Instantiator {
        active: shell.ownPictures
        model: ScreenModel
        delegate: Instantiator {
            id: onScreen
            required property string screenName
            model: Spaces
            delegate: SpacePicture {
                required property string spaceId
                space: spaceId
                screen: shell.screenNamed(onScreen.screenName)
                wallpaper: shell.pictureOf(spaceId)
            }
        }
    }
    // Wallpaper Engine
    readonly property var live: [ShellState.demo || !ShellSettings.wallpaperOnAllSpaces ? "" : ShellSettings.wallpaper, Qt.application.screens.map(s => s.name), ShellSettings.engineFps, ShellSettings.engineSound, ShellSettings.engineReacts]
    onLiveChanged: playLive()
    function playLive() { LiveWallpaper.play(live[0], live[1], live[2], live[3], live[4]) }
    readonly property bool liveShowing: LiveWallpaper.showing
    onLiveShowingChanged: { desktops.active = false; desktops.active = true }
    readonly property url mainWallpaper: wallpaperOn(MainScreen.name)   // the lock screen's too
    onMainWallpaperChanged: ShellState.publishWallpaper(mainWallpaper)
    // The screen saver's pictures (Settings > Wallpaper > Screen Saver); none = whatever the desktop shows
    function saverPicture(night) {
        const v = ShellSettings.screenSaverVariant, name = ShellSettings.screenSaverWallpaper || ShellSettings.wallpaper
        if (v === "desktop" && name === ShellSettings.wallpaper) return ""
        return AssetPaths.wallpaper(name, v === "time" ? night : v === "dark" || (v === "desktop" && Tokens.dark))
    }
    readonly property var saver: [saverPicture(false), saverPicture(true), MainScreen.name]
    onSaverChanged: ShellState.publishSaver(saver[0], saver[1], saver[2])
    readonly property bool dark: ShellState.dark
    onDarkChanged: GlassLink.setDark(dark)
    readonly property bool barHides: ["always", "desktop"].includes(ShellSettings.menuBarAutohide)
    onBarHidesChanged: GlassLink.setBarHides(barHides)
    readonly property bool barStays: ["desktop", "never"].includes(ShellSettings.menuBarAutohide)   // over full-screen windows
    onBarStaysChanged: GlassLink.setBarStays(barStays)
    property Binding barAway: Binding { target: LayerShell; property: "barAway"; value: GlassLink.barHides }
    Component.onCompleted: { playLive(); GlassLink.setDark(dark); GlassLink.setBarHides(barHides); GlassLink.setBarStays(barStays); ShellState.publishWallpaper(mainWallpaper); ShellState.publishSpaces(spacePictures); ShellState.publishSaver(saver[0], saver[1], saver[2]); if (ShellState.demo) SystemStatus.applyDemo() }

    // macOS "Main display" = KDE output priority 1 (MainScreen, libkscreen). Popups live there; Qt's first screen is
    // only the order outputs appeared in.
    function screenNamed(name) {
        const ss = Qt.application.screens
        for (let i = 0; i < ss.length; ++i)
            if (ss[i].name === name)
                return ss[i]
        return null
    }
    readonly property var mainScreen: {
        const ss = Qt.application.screens
        for (let i = 0; i < ss.length; ++i)
            if (ss[i].name === MainScreen.name)
                return ss[i]
        return ss[0]
    }
    // What a click on a display's menu bar, Dock or desktop opens belongs on that display; the keyboard's (Spotlight,
    // Cmd+Tab) on the main one.
    readonly property var popupScreen: LayerShell.popupScreen !== "" && screenNamed(LayerShell.popupScreen) || mainScreen
    property Connections presses: Connections {
        target: LayerShell
        function onPressedOn(name) {
            if (name !== shell.popupScreen.name) { ShellState.CloseAll(); LayerShell.popupsMoving(); LayerShell.popupScreen = name === shell.mainScreen.name ? "" : name }
            shell.popupReset.restart()
        }
        // Without this it stayed "open" where nobody could see it: the next press of its key closed it instead of showing it
        function onPopupLost() {
            const front = WindowTracker.frontWindowId()
            ShellState.CloseAll()
            ShellState.SwitcherCancel()
            ShellState.cancelSession()
            Jarvis.writeOpen = false
            LayerShell.popupsMoving()
            if (front !== "") WindowTracker.activateWindow(front)   // KWin gives the keyboard to nobody
        }
    }
    property Timer popupReset: Timer {
        interval: 1500
        onTriggered: if (shell.surfaceOpen || ShellState.openStack !== "" || ShellState.appsOpen) restart(); else LayerShell.popupScreen = ""
    }
    property Instantiator desktops: Instantiator {
        model: ScreenModel
        delegate: Desktop { required property string screenName; screen: shell.screenNamed(screenName); wallpaper: shell.wallpaperOn(screenName); clear: shell.liveShowing || shell.ownPictures }
    }
    // Over a full-screen app nothing of the desktop shows. KWin keeps it above the bar and the Dock only while it is the
    // active window, so with a menu, Control Center or Spotlight open they would pop up over it: blank them until the
    // app has the focus again. Never without a full-screen window and an open surface.
    readonly property bool surfaceOpen: ShellState.openMenu !== "" || ShellState.controlCenterOpen || ShellState.spotlightOpen
        || ShellState.notificationCenterOpen || ShellState.switcherOpen || ShellState.confirmSession !== ""
    onSurfaceOpenChanged: if (!surfaceOpen) refocused.restart()
    property Timer refocused: Timer { interval: 700 }   // the fade-out, then KWin raises the app again
    readonly property bool blankCovered: surfaceOpen || refocused.running
    function covered(name) { return blankCovered && GlassLink.fullScreenScreens.includes(name) }

    property Instantiator menuBars: Instantiator {
        model: ScreenModel
        delegate: MenuBar {
            id: menuBar
            required property string screenName
            required property int index
            screen: shell.screenNamed(screenName); wallpaper: shell.wallpaperOn(screenName)
            readonly property var over: shell.fullScreenBars.count > index ? shell.fullScreenBars.objectAt(index) : null
            answersKeys: !(over && over.shown)
            overFullScreen: GlassLink.barStays.includes(screenName)
            covered: !overFullScreen && shell.covered(screenName)
            away: GlassLink.barHides && !overFullScreen
            reserves: !GlassLink.barHides
        }
    }
    // the bar that slides over a full-screen app at the top edge
    property Instantiator fullScreenBars: Instantiator {
        model: ScreenModel
        delegate: FullScreenBar { screen: shell.screenNamed(screenName); wallpaper: shell.wallpaperOn(screenName) }
    }
    // the green button's menu: Move & Resize, Fill & Arrange, Full Screen
    property TileMenu tileMenu: TileMenu { screenFor: (name) => shell.screenNamed(name) }
    property Instantiator docks: Instantiator {
        model: ScreenModel
        delegate: Dock { required property string screenName; covered: shell.covered(screenName); screen: shell.screenNamed(screenName); downloads: shell.downloads }
    }

    function dockOn(name) {
        for (let i = 0; i < docks.count; ++i) { const d = docks.objectAt(i); if (d && d.screenName === name) return d }
        return null
    }

    // Dock Stacks (5.2): Downloads, live; its options come from its Dock menu
    property FolderStack downloads: FolderStack { stackId: "downloads"; path: "downloads" }
    // System Settings > Desktop & Dock edits the stack options in shell.conf too
    property Connections stackOptions: Connections {
        target: ShellSettings
        function onChanged() { shell.downloads.reloadOptions() }
    }
    property OnDemand stackPopup: OnDemand {
        id: stackHost
        wanted: ShellState.openStack !== ""
        StackPopup { live: stackHost.live; screen: shell.popupScreen; stacks: ({ downloads: shell.downloads }) }
    }
    property Connections stackActions: Connections {
        target: ShellState
        function onStackAction(id, key, value) {
            const s = id === "downloads" ? shell.downloads : null
            if (!s) return
            if (key === "sort") s.sortBy = value
            else if (key === "display") s.displayAs = value
            else if (key === "view") s.viewAs = value
            else if (key === "open") s.openFolder()
        }
    }

    property MenuPopup menuPopup: MenuPopup { screen: shell.popupScreen }
    property Spotlight spotlight: Spotlight { screen: shell.popupScreen; dock: shell.dockOn(shell.popupScreen.name) }
    property ControlCenter controlCenter: ControlCenter { screen: shell.popupScreen }
    property Banners banners: Banners { screen: shell.mainScreen }
    property NotificationCenter notificationCenter: NotificationCenter { screen: shell.popupScreen; wallpaper: shell.wallpaperOn(shell.popupScreen ? shell.popupScreen.name : "") }
    property OnDemand widgetGallery: OnDemand { wanted: WidgetsModel.editing; WidgetGallery { screen: shell.mainScreen } }
    property OnDemand widgetEditor: OnDemand { id: weditorHost; wanted: WidgetsModel.configuring >= 0; WidgetEditor { live: weditorHost.live; screen: shell.mainScreen } }
    property OnDemand hoverText: OnDemand { id: hoverHost; wanted: HoverText.text !== ""; HoverTextPanel { live: hoverHost.live; screen: shell.screenNamed(HoverText.screen) || shell.mainScreen } }
    property Hud hud: Hud { screen: shell.mainScreen; menuBars: shell.menuBars }
    property Switcher switcher: Switcher { screen: shell.mainScreen }
    property OnDemand appsView: OnDemand {
        id: appsHost
        wanted: ShellState.appsOpen || ShellState.appsTracking
        AppsView { live: appsHost.live; screen: shell.popupScreen; dock: shell.dockOn(shell.popupScreen.name) }
    }
    property OnDemand sessionDialog: OnDemand {
        id: sessionHost
        wanted: ShellState.confirmSession !== ""
        SessionDialog { live: sessionHost.live; screen: shell.mainScreen }
    }
    property OnDemand forceQuit: OnDemand { ForceQuit { screen: shell.mainScreen } }
    property Connections forceQuitRequests: Connections {
        target: ShellState
        function onForceQuitRequested() { shell.forceQuit.need().show_() }
    }
    property OnDemand aboutPanel: OnDemand { AboutPanel { screen: shell.mainScreen } }
    property Connections aboutRequests: Connections {
        target: AppInfo
        function onShown() { shell.aboutPanel.need().present() }
    }
    property OnDemand shellAlert: OnDemand {
        id: alertHost
        wanted: (Alerts.current.buttons || []).length > 0
        ShellAlert { live: alertHost.live; screen: shell.mainScreen }
    }
    property Connections trashSound: Connections {
        target: DesktopFiles
        function onTrashed() { ShellState.playSound("trash") }
    }
    property Connections uninstalled: Connections {
        target: AppRemover
        function onRemoved(appId) { ShellSettings.unpin(appId); AppsModel.reload(); ShellState.playSound("trash") }
    }
    // one per screen: with a selector on the main screen only, a drag on the other display clicked through to the
    // desktop, took the keyboard with it, and Esc no longer cancelled
    property OnDemand regionSelectors: OnDemand {
        id: selectorHost
        wanted: Screenshots.selecting
        model: ScreenModel
        delegate: RegionSelector { required property string screenName; live: selectorHost.live; screen: shell.screenNamed(screenName) }
    }
    // typing goes on in the front window after Cmd+Shift+4 (KWin leaves no window active when the selectors unmap)
    property Timer refocusTimer: Timer { interval: 50; onTriggered: WindowTracker.refocusActive() }
    property Connections selectionDone: Connections {
        target: Screenshots
        function onSelectingChanged() { if (!Screenshots.selecting) shell.refocusTimer.restart() }
        function onCancelled() { ShellState.tellScreenshotDone("") }
    }
    property OnDemand screenshotThumb: OnDemand { Thumbnail { screen: shell.mainScreen } }
    property Connections screenshotResults: Connections {
        target: Screenshots
        function onCaptured(f) { shell.screenshotThumb.need().present(f); ShellState.tellScreenshotDone(f) }
        function onFailed(reason) { console.warn("screenshot failed:", reason); ShellState.tellScreenshotDone("") }
    }
    property Connections screenshotKeys: Connections {
        target: ShellState
        function onScreenshotRequested(kind) {
            ShellState.CloseAll()
            if (kind === 4) Screenshots.beginSelection()
            else Screenshots.captureScreen(MainScreen.name)
        }
        function onLaunchRequested(appId) { AppsModel.launch(appId) }
    }

    property Binding jarvisFrontApp: Binding { target: Jarvis; property: "frontAppName"; value: shell.frontApp.name || "" }
    // Jarvis hand-off from D-Bus (ShellState.ShowJarvis, harness --open jarvis:<question>)
    property Connections jarvisRequests: Connections {
        target: ShellState
        function onJarvisRequested(question) {
            Jarvis.openCard()
            ShellState.ShowSpotlight("")
            if (question !== "") Jarvis.ask(question)
        }
        // Opt+Space: push-to-talk while held, toggle on tap (Jarvis tells the two apart)
        function onVoiceKey(pressed) { pressed ? Jarvis.voicePress() : Jarvis.voiceRelease() }
        // Opt+Cmd+J / Edit > Write with Jarvis… / org.shelf.Shell.WriteWithJarvis
        function onWriteRequested(text, service, id) {
            ShellState.CloseAll()
            Jarvis.openWrite(text, service, id)
        }
    }
    // a spoken question was heard: the answer streams into Spotlight's card under the pill
    property Connections jarvisVoice: Connections {
        target: Jarvis
        function onVoiceAsked() { if (!ShellState.spotlightOpen) ShellState.ShowSpotlight("") }
    }
    property OnDemand voicePill: OnDemand {
        id: voiceHost
        wanted: Jarvis.voiceState !== "idle"
        VoicePill { live: voiceHost.live; screen: shell.mainScreen }
    }
    property OnDemand writePanel: OnDemand {
        id: writeHost
        wanted: Jarvis.writeOpen
        WritePanel { live: writeHost.live; screen: shell.mainScreen }
    }

    // Emoji & Symbols: Ctrl+Cmd+Space, or Edit > Emoji & Symbols in an app
    property OnDemand emojiPanel: OnDemand {
        id: emojiHost
        wanted: EmojiPicker.open
        EmojiPanel { live: emojiHost.live; screen: shell.screenNamed(EmojiPicker.screenName) || shell.mainScreen }
    }
    property Connections emojiKeys: Connections { target: ShellState; function onEmojiRequested() { EmojiPicker.toggle() } }
    property Connections emojiPaste: Connections { target: EmojiPicker; function onKeysWanted(chord) { ShellState.sendKeys(chord) } }

    // Media keys: 16 steps like macOS; the HUD shows the new value.
    property Connections keys: Connections {
        target: ShellState
        function onMediaKey(key) {
            if (key.startsWith("media-")) {   // to the player that is shown
                if (key === "media-playpause") Media.playPause()
                else if (key === "media-next") Media.next()
                else if (key === "media-previous") Media.previous()
                else if (key === "media-stop") Media.stop()
                else if (key === "media-pause") Media.pause()
                return
            }
            const step = 1 / Tokens.hudSteps
            if (key === "volume-up") return SystemStatus.stepVolume(step)   // the HUD follows in onVolumeStepped
            if (key === "volume-down") return SystemStatus.stepVolume(-step)
            if (key === "volume-mute") return SystemStatus.stepVolume(0)
            if (key === "brightness-up") SystemStatus.setBrightness(SystemStatus.brightness + step)
            else if (key === "brightness-down") SystemStatus.setBrightness(SystemStatus.brightness - step)
            ShellState.ShowHud("brightness", SystemStatus.brightness)
        }
        function onControlCenterOpenChanged() { SystemStatus.setWatched(ShellState.controlCenterOpen) }
        function onSpotlightOpenChanged() { if (ShellState.spotlightOpen) SystemStatus.refresh() }   // its actions show Mute/Wi-Fi/Bluetooth as on or off
    }
    // Now Playing's artwork or title was clicked: the player's window comes forward; without a player, Music opens
    property Connections openPlayer: Connections {
        target: Media
        function onOpenRequested(appIds) {
            for (const id of appIds) {
                if (id === "") continue
                const win = WindowTracker.runningAppIds.find((r) => r === id || AppsModel.forAppId(r).appId === id)
                if (win !== undefined && WindowTracker.activateApp(win)) return
            }
            if (appIds.includes("org.shelf.music")) AppsModel.launch("org.shelf.music")   // closed, or its window is
            else Media.raise()
        }
    }
    // closing Music's window, the MiniPlayer, its menus' commands
    property MusicApp musicApp: MusicApp { screen: shell.mainScreen; screenFor: (name) => shell.screenNamed(name) }
    property Connections volumeKeys: Connections {
        target: SystemStatus
        function onVolumeStepped() { ShellState.ShowHud("volume", SystemStatus.volume) }
    }
}
