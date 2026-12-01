import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Wallpaper + desktop widgets (IDEA.md 5.9). Background layer, behind everything.
// Golden Gate widgets: a dimmed, wallpaper-tinted translucent card with a light rim (ref 01, 03).
Window {
    id: desk
    property url wallpaper
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "#30302e"
    title: "shelf-desktop"
    visible: false
    Component.onCompleted: {
        LayerShell.configure(desk, "shelf-desktop", ["top", "bottom", "left", "right"], -1, "background", "none")
        visible = true
    }

    Image {
        id: wp
        anchors.fill: parent
        source: desk.wallpaper
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(desk.width * Screen.devicePixelRatio, desk.height * Screen.devicePixelRatio)
        asynchronous: true
    }
    MouseArea {
        anchors.fill: parent
        onPressed: ShellState.CloseAll()
    }

    Row {
        x: Tokens.widgetsMargin
        y: Tokens.menuBarHeight + Tokens.widgetsMargin
        spacing: Tokens.widgetsGap
        CalendarWidget { wallpaper: desk.wallpaper; screenSize: Qt.size(desk.width, desk.height) }
        WeatherWidget { wallpaper: desk.wallpaper; screenSize: Qt.size(desk.width, desk.height) }
    }
}
