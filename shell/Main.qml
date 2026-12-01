import QtQuick
import QtQml
import QtQuick.Window
import ShelfKit
import ShelfShell

// Root of shelf-shell: per-screen desktop, menu bar and Dock; single popups on the primary screen.
QtObject {
    id: shell

    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellState.dark }
    readonly property url wallpaper: AssetPaths.wallpaper("golden-gate", Tokens.dark)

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
        delegate: Dock { required property var modelData; screen: modelData }
    }

    property MenuPopup menuPopup: MenuPopup { screen: Qt.application.screens[0] }
    property Spotlight spotlight: Spotlight { screen: Qt.application.screens[0] }
    property ControlCenter controlCenter: ControlCenter { screen: Qt.application.screens[0] }
    property Banners banners: Banners { screen: Qt.application.screens[0] }
    property NotificationCenter notificationCenter: NotificationCenter { screen: Qt.application.screens[0]; wallpaper: shell.wallpaper }
    property Hud hud: Hud { screen: Qt.application.screens[0] }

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
