import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Volume / brightness HUD (IDEA.md 5.13), macOS 27.2 style (SPEC-dark.md 4b): a glass rounded rectangle under the
// menu bar, horizontally centred on its menu-bar item (Sound for volume; Control Center's spot, which shows a
// Display glyph meanwhile, for brightness), with one large glyph on the left and a 16-segment bar. No title.
// Muted = speaker with a slash and every segment empty. Shown for hudDurationMs; volume changes play the tick.
Window {
    id: hud
    width: Tokens.hudWidth
    height: Tokens.hudHeight
    color: "transparent"
    title: "shelf-hud"
    visible: false
    // set by Main.qml: the menu bars, to find the item the HUD hangs under
    property var menuBars: null
    property bool shown: false

    readonly property bool volume: ShellState.hudKind !== "brightness"
    readonly property bool muted: ShellState.hudKind === "mute" || (volume && ShellState.hudValue <= 0)
    readonly property int steps: Tokens.hudSteps
    readonly property int level: muted ? 0 : Math.round(ShellState.hudValue * steps)

    Component.onCompleted: {
        LayerShell.configure(hud, "shelf-hud", ["top", "left"], -1, "overlay", "none",
                             { top: Tokens.menuBarHeight + Tokens.hudTopGap, left: hud.leftFor(-1) })
        visible = Qt.binding(() => (hud.shown || content.opacity > 0) && !ShellState.controlCenterOpen)
    }
    // x of the HUD's left edge: centred on the menu-bar item's centre (screen x), clamped inside the screen
    function leftFor(cx) {
        const sw = hud.screen ? hud.screen.width : 1440
        if (cx < 0) cx = sw - Tokens.hudScreenInset - hud.width / 2
        return Math.round(Math.max(Tokens.hudScreenInset, Math.min(sw - hud.width - Tokens.hudScreenInset, cx - hud.width / 2)))
    }
    Connections {
        target: ShellState
        function onHudChanged() {
            const mb = hud.menuBars ? hud.menuBars.objectAt(0) : null
            const cx = mb ? mb.hudAnchorX(hud.volume ? "volume" : "brightness") : -1
            LayerShell.setMargins(hud, { top: Tokens.menuBarHeight + Tokens.hudTopGap, left: hud.leftFor(cx) })
            hud.shown = true
            hide.restart()
            if (hud.volume) ShellState.playSound("volume-tick")
        }
    }
    Timer { id: hide; interval: Tokens.hudDurationMs; onTriggered: hud.shown = false }

    Item {
        id: content
        anchors.fill: parent
        opacity: hud.shown ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Tokens.popoverDuration } }

        Rectangle {   // glass fill over shelf-glass's blur + the 1 px bright rim
            anchors.fill: parent
            radius: Tokens.hudRadius
            color: Tokens.hudFill
            border.width: Tokens.hudRimWidth
            border.color: Tokens.hudRim
        }
        SFSymbol {
            x: Tokens.hudIconX
            anchors.verticalCenter: parent.verticalCenter
            pointSize: Tokens.hudIconPointSize
            color: Tokens.hudGlyph
            name: !hud.volume ? "sun.max"
                  : hud.muted ? "speaker.slash"
                  : hud.level <= hud.steps / 3 ? "speaker.wave.1"
                  : hud.level <= hud.steps * 2 / 3 ? "speaker.wave.2" : "speaker.wave.3"
        }
        Row {   // 16 segments, vertically centred; filled up to the level
            id: segs
            x: Tokens.hudBarX
            anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.hudSegmentGap
            readonly property real segW: (hud.width - Tokens.hudBarX - Tokens.hudBarRightInset - (hud.steps - 1) * spacing) / hud.steps
            Repeater {
                model: hud.steps
                Rectangle {
                    required property int index
                    width: segs.segW
                    height: Tokens.hudSegmentHeight
                    radius: height / 2
                    color: index < hud.level ? Tokens.hudSegmentOn : Tokens.hudSegmentOff
                }
            }
        }
    }
}
