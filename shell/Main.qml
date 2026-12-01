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
}
