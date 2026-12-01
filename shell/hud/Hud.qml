import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Volume / brightness HUD (IDEA.md 5.13): glassy pill top-right under the menu bar for 1.5 s, volume tick sound.
// Golden Gate keeps the clearer glass for these pop-ups (Ars Technica).
Window {
    id: hud
    width: Tokens.hudWidth
    height: Tokens.hudHeight
    color: "transparent"
    title: "shelf-hud"
    visible: false
    property bool shown: false

    Component.onCompleted: {
        LayerShell.configure(hud, "shelf-hud", ["top", "right"], -1, "overlay", "none",
                             { top: Tokens.menuBarHeight + Tokens.controlCenterTopGap, right: Tokens.controlCenterRightMargin })
        visible = Qt.binding(() => hud.shown && !ShellState.controlCenterOpen)
    }
    Connections {
        target: ShellState
        function onHudChanged() {
            hud.shown = true
            hide.restart()
            if (ShellState.hudKind === "volume") ShellState.playSound("volume-tick")
        }
    }
    Timer { id: hide; interval: Tokens.hudDurationMs; onTriggered: hud.shown = false }

    readonly property bool volume: ShellState.hudKind === "volume"
    readonly property color ink: Tokens.dark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.85)
    Capsule { anchors.fill: parent; clear: true }
    CCSlider {
        title: hud.volume ? "Sound" : "Display"
        leading: hud.volume ? "speaker.fill" : "sun.min"
        trailing: hud.volume ? "speaker.wave.3.fill" : "sun.max"
        ink: hud.ink; ink2: hud.ink
        value: ShellState.hudValue
        onMoved: (v) => hud.volume ? SystemStatus.setVolume(v) : SystemStatus.setBrightness(v)
    }
}
