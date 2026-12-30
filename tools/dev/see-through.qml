// see-through.py: sharp black and white stripes, and over them a window that is half see-through and asks for no blur
import QtQuick
import QtQuick.Window
QtObject {
    property Window stripes: Window {
        visible: true; title: "stripes"; width: 1000; height: 600; flags: Qt.FramelessWindowHint
        Row { Repeater { model: 125; Rectangle { required property int index; width: 8; height: 600; color: index % 2 ? "white" : "black" } } }
    }
    property Timer later: Timer { interval: 1500; running: !Qt.application.arguments.includes("stripes"); onTriggered: glass.visible = true }
    property Window glass: Window {
        title: "see-through"; width: 700; height: 400; flags: Qt.FramelessWindowHint; color: "#40204060"
    }
}
