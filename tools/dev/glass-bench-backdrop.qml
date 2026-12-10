import QtQuick
import QtQuick.Window

// Backdrop for tools/dev/glass-bench.sh: a screen-sized window that changes under every glass surface on every
// frame (BENCH_BACKDROP=moving: stripes scroll, a block crosses the screen) or never (static: only the shell's own
// clock/caret change), so the effect's cost is measured in its worst and its common case.
Window {
    id: win
    title: "glass-bench backdrop"
    width: Screen.width; height: Screen.height
    flags: Qt.FramelessWindowHint
    visible: true
    readonly property bool moving: Qt.application.arguments.indexOf("static") < 0
    property real phase: 0
    NumberAnimation on phase { from: 0; to: 1; duration: 4000; loops: Animation.Infinite; running: win.moving }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#ff5f6d" }
            GradientStop { position: 0.5; color: "#ffc371" }
            GradientStop { position: 1.0; color: "#2193b0" }
        }
    }
    Repeater {
        model: Math.ceil(win.width / 40) + 2
        Rectangle {
            required property int index
            x: (index - 1) * 40 + win.phase * 120 % 120; y: 0
            width: 14; height: win.height
            color: index % 3 === 0 ? "#111111" : index % 3 === 1 ? "#ffffff" : "#6a00ff"
        }
    }
    // a window-sized block sweeping across: the "moving window behind glass" case
    Rectangle {
        x: -width + win.phase * (win.width + width); y: win.height * 0.08
        width: win.width * 0.3; height: win.height * 0.84
        radius: 12; color: "#1d6fd8"; border.color: "white"; border.width: 3
        Text { anchors.centerIn: parent; text: "Window"; color: "white"; font.pixelSize: 64; font.bold: true }
    }
}
