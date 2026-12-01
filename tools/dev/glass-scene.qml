import QtQuick
import QtQuick.Window

// Busy, high-contrast backdrop so blur, saturation and the edge lens are visible in captures.
// App windows live in glass-apps.qml and are launched afterwards so they stack on top.
Window {
    title: "backdrop"
    width: 1280; height: 800
    flags: Qt.FramelessWindowHint
    visible: true
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#ff5f6d" }
            GradientStop { position: 0.5; color: "#ffc371" }
            GradientStop { position: 1.0; color: "#2193b0" }
        }
    }
    // vertical stripes over the whole height: under glass they must become soft colour
    Repeater {
        model: 32
        Rectangle {
            required property int index
            x: index * 40; y: 0
            width: 14; height: parent.height
            color: index % 3 === 0 ? "#111111" : index % 3 === 1 ? "#ffffff" : "#6a00ff"
        }
    }
    Text { x: 480; y: 360; text: "Shelf"; font.pixelSize: 120; font.bold: true; color: "#222" }
}
