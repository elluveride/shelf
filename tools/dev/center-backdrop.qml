import QtQuick
import QtQuick.Window

// Backdrop for tools/dev/center-motion.py: covers the screen with a picture (args: <picture>), pixel for pixel.
Window {
    visible: true
    flags: Qt.FramelessWindowHint
    title: "center backdrop"
    color: "black"
    width: Screen.width; height: Screen.height
    Image { anchors.fill: parent; source: "file://" + Qt.application.arguments[Qt.application.arguments.length - 1]; smooth: false }
}
