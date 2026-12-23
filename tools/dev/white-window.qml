import QtQuick
import QtQuick.Window

// A maximised white page with black text: the worst backdrop for white labels on glass (bright-windows.py).
QtObject {
    property Window page: Window {
        title: "White page"
        visible: true
        visibility: Window.Maximized
        color: "white"
        Text { anchors { fill: parent; margins: 40 } wrapMode: Text.Wrap; font.pixelSize: 15; text: Array(120).join("The quick brown fox jumps over the lazy dog. ") }
    }
}
