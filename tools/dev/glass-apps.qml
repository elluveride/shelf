import QtQuick
import QtQuick.Window

// Mapped after the backdrop so it stacks on top: one server-side decorated window, one frameless (CSD-style).
// QtObject root (not Item) so the qml runtime doesn't add its own wrapper window.
QtObject {
    property Window csd: Window {
        title: "csd"
        width: 900; height: 150
        flags: Qt.FramelessWindowHint
        visible: true
        color: "#f5f5f5"
        Text { anchors.centerIn: parent; text: "frameless (CSD) window"; font.pixelSize: 16 }
    }
    property Window app: Window {
        title: "Untitled — TextEdit"
        width: 520; height: 340
        visible: true
        color: "#ffffff"
        Text { anchors.centerIn: parent; text: "decorated window (SSD)"; font.pixelSize: 16 }
    }
}
