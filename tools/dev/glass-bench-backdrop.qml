import QtQuick
import QtQuick.Window

// Backdrop for tools/dev/glass-bench.sh: a screen-sized window that changes under every glass surface on every
// frame (BENCH_BACKDROP=moving: stripes scroll, a block crosses the screen) or never (static: only the shell's own
// clock/caret change), so the effect's cost is measured in its worst and its common case. step/stepclose: still,
// then one jump at stepAt (ms) plus a second window ("mover") the bench script slides under the glass.
Window {
    id: win
    title: "glass-bench backdrop"
    width: Screen.width; height: Screen.height
    flags: Qt.FramelessWindowHint
    visible: true
    readonly property var args: Qt.application.arguments
    readonly property bool moving: args.indexOf("moving") >= 0
    readonly property bool stepMode: args.indexOf("step") >= 0 || args.indexOf("stepclose") >= 0
    readonly property int stepAt: {
        for (const a of args)
            if (a.startsWith("stepAt=")) return parseInt(a.slice(7))
        return 10000
    }
    property real phase: 0
    // step modes: one jump of the backdrop (stripes and the block move) at stepAt, the mover closes 800 ms later
    Timer { interval: win.stepAt; running: win.stepMode; onTriggered: win.phase = 0.62 }
    Timer { interval: win.stepAt + 800; running: win.args.indexOf("stepclose") >= 0; onTriggered: mover.visible = false }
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

    // step modes: a second real window the bench script slides under the glass surface
    Window {
        id: mover
        title: "glass-bench mover"
        width: 460; height: 330
        flags: Qt.FramelessWindowHint
        visible: win.stepMode
        color: "#e8323c"
        Rectangle { anchors.fill: parent; anchors.margins: 30; color: "#ffe14d" }
        Text { anchors.centerIn: parent; text: "Mover"; font.pixelSize: 72; font.bold: true; color: "#111" }
    }
}
