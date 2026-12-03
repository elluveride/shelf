import QtQuick
import QtQml
import QtQuick.Window
import ShelfKit
import ShelfShell

// Root of shelf-shell: per-screen desktop, menu bar and Dock; single popups on the primary screen.
QtObject {
    id: shell

    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellState.dark }
    property Binding darkIconsBinding: Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconStyle === "dark-always" || (ShellSettings.iconStyle === "dark-auto" && ShellState.dark)
    }
    // System Settings > Appearance: theme colour (Multicolor = apps choose; Shelf's own surfaces use blue) and the
    // Liquid Glass slider (unset = the token default)
    property Binding accentBinding: Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    property Binding glassBinding: Binding {
        target: Tokens; property: "glassOpacity"; when: ShellSettings.glassOpacity >= 0
        value: ShellSettings.glassOpacity
    }

    // Frontmost app -> menu bar name + global menu address (IDEA.md 5.1). No toplevel focused = Finder.
    readonly property var frontApp: AppsModel.forAppId(WindowTracker.activeAppId)
    property Binding activeAppBinding: Binding {
        target: ShellState; property: "activeApp"
        value: WindowTracker.activeAppId === "" ? "Finder"
               : (shell.frontApp.name || shell.prettyAppId(WindowTracker.activeAppId))
    }
    function prettyAppId(id) {
        const last = id.split(".").pop()
        return last.charAt(0).toUpperCase() + last.slice(1)
    }
    property Connections menuAddress: Connections {
        target: WindowTracker
        function onActiveChanged() { AppMenu.setAddress(WindowTracker.activeMenuService, WindowTracker.activeMenuPath) }
    }
    // System Settings > Wallpaper: the chosen set; dynamic sets show their light/dark frame per the appearance
    readonly property url wallpaper: AssetPaths.wallpaper(ShellSettings.wallpaper,
        ShellSettings.wallpaperVariant === "auto" ? Tokens.dark : ShellSettings.wallpaperVariant === "dark")
    onWallpaperChanged: ShellState.publishWallpaper(wallpaper)
    Component.onCompleted: { ShellState.publishWallpaper(wallpaper); if (ShellState.demo) SystemStatus.applyDemo() }

    property Instantiator desktops: Instantiator {
        model: Qt.application.screens
        delegate: Desktop { required property var modelData; screen: modelData; wallpaper: shell.wallpaper }
    }
    property Instantiator menuBars: Instantiator {
        model: Qt.application.screens
        delegate: MenuBar { required property var modelData; screen: modelData; wallpaper: shell.wallpaper }
    }
    property Instantiator docks: Instantiator {
        model: Qt.application.screens
        delegate: Dock { required property var modelData; screen: modelData; downloads: shell.downloads }
    }

    // Dock Stacks (5.2): Downloads, live; its options come from its Dock menu
    property FolderStack downloads: FolderStack { stackId: "downloads"; path: "downloads" }
    // System Settings > Desktop & Dock edits the stack options in shell.conf too
    property Connections stackOptions: Connections {
        target: ShellSettings
        function onChanged() { shell.downloads.reloadOptions() }
    }
    property StackPopup stackPopup: StackPopup { screen: Qt.application.screens[0]; stacks: ({ downloads: shell.downloads }) }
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

    property MenuPopup menuPopup: MenuPopup { screen: Qt.application.screens[0] }
    property Spotlight spotlight: Spotlight { screen: Qt.application.screens[0] }
    property ControlCenter controlCenter: ControlCenter { screen: Qt.application.screens[0] }
    property Banners banners: Banners { screen: Qt.application.screens[0] }
    property NotificationCenter notificationCenter: NotificationCenter { screen: Qt.application.screens[0]; wallpaper: shell.wallpaper }
    property WidgetGallery widgetGallery: WidgetGallery { screen: Qt.application.screens[0] }
    property Hud hud: Hud { screen: Qt.application.screens[0]; menuBars: shell.menuBars }
    property Switcher switcher: Switcher { screen: Qt.application.screens[0] }
    property AppsView appsView: AppsView { screen: Qt.application.screens[0] }
    property SessionDialog sessionDialog: SessionDialog { screen: Qt.application.screens[0] }
    property RegionSelector regionSelector: RegionSelector { screen: Qt.application.screens[0] }
    property Thumbnail screenshotThumb: Thumbnail { screen: Qt.application.screens[0] }
    property Connections screenshotKeys: Connections {
        target: ShellState
        function onScreenshotRequested(kind) {
            ShellState.CloseAll()
            if (kind === 4) Screenshots.beginSelection()
            else Screenshots.captureScreen()
        }
    }

    // Media keys: 16 steps like macOS; the HUD shows the new value.
    property Connections keys: Connections {
        target: ShellState
        function onMediaKey(key) {
            const step = 1 / Tokens.hudSteps
            if (key === "volume-up") SystemStatus.setVolume(SystemStatus.volume + step)
            else if (key === "volume-down") SystemStatus.setVolume(SystemStatus.volume - step)
            else if (key === "volume-mute") SystemStatus.setVolume(SystemStatus.volume > 0 ? 0 : 0.5)
            else if (key === "brightness-up") SystemStatus.setBrightness(SystemStatus.brightness + step)
            else if (key === "brightness-down") SystemStatus.setBrightness(SystemStatus.brightness - step)
            const vol = key.startsWith("volume")
            ShellState.ShowHud(vol ? "volume" : "brightness", vol ? SystemStatus.volume : SystemStatus.brightness)
        }
    }
}
