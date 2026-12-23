import QtQuick
import QtQuick.Window

// A stand-in full-screen app (movie player) for the checks in fullscreen-bar.py
Window {
    visible: true
    visibility: Window.FullScreen
    title: "Full Screen Test"
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#f2efe6" }
            GradientStop { position: 1; color: "#4a6fa5" }
        }
        Repeater {   // detail under the bar: the glass has to blur it
            model: 40
            Rectangle { required property int index; x: index * 72; width: 36; height: 60; color: "#c0392b" }
        }
        Text { anchors.centerIn: parent; text: "Full-screen app"; font.pixelSize: 48; color: "white" }
    }
}
