import QtQuick
import QtQuick.Window
import ShelfShell

// The wallpaper of one Space on one display, while "Show on all Spaces" is off. shelf-glass puts it on its Space by the scope
// (kwin/effects/glass/spaces.h). The desktop with its icons and widgets lies above, see-through (Desktop.clear).
Window {
    id: pic
    required property string space
    property url wallpaper
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "#30302e"
    title: "shelf-space"
    visible: false
    Component.onCompleted: {
        LayerShell.configure(pic, "shelf-space:" + space, ["top", "bottom", "left", "right"], -1, "background", "none")
        visible = true
    }
    Image {
        anchors.fill: parent
        source: pic.wallpaper.toString() !== "" ? "image://wallpaper/" + encodeURIComponent(pic.wallpaper.toString()) : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(pic.width * Screen.devicePixelRatio, pic.height * Screen.devicePixelRatio)
        asynchronous: true
    }
}
