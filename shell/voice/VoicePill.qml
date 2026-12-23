import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Jarvis push-to-talk pill (IDEA.md 7.2/7.3; ref design/reference-pack/web/07-siri-pill.webp): Opt+Space held =
// talk, released = send; a tap keeps listening until the next tap. A near-black glass bar hangs from the top of the
// screen over the menu bar, the Siri rim glows while listening, and the transcript shows with " – Ask Jarvis" before
// the answer card takes over in Spotlight. Without whisper.cpp it says exactly what to install.
// The surface is a fixed size (no configure round trip per state); blur and input follow the pill.
Window {
    id: pillWin
    property bool live: true   // OnDemand: complete and allowed to open
    readonly property real maxHeight: Tokens.voicePillMinHeight * 3
    width: Tokens.voicePillWidth
    height: maxHeight
    color: "transparent"
    title: "shelf-voice"
    visible: false

    readonly property string vstate: Jarvis.voiceState
    readonly property bool open: live && vstate !== "idle"
    readonly property bool listening: vstate === "listening"
    readonly property bool problem: vstate === "unavailable" || vstate === "error"

    PanelMotion {
        id: motion
        window: pillWin
        target: stage
        open: pillWin.open
        keyboard: "none"
        scaleFrom: Tokens.appearScaleFrom
        origin: Qt.point(pill.width / 2, 0)
    }
    Component.onCompleted: {
        LayerShell.configure(pillWin, "shelf-voice", ["top"], -1, "overlay", "none", { top: Tokens.voicePillTop })
        visible = Qt.binding(() => motion.shown)
    }
    // Qt creates the layer surface on show: a region set from onVisibleChanged can land before the surface exists, so
    // also set it with the first frames (the pill is often already at its final height and never resizes)
    property int framesToSync: 0
    onVisibleChanged: if (visible) { framesToSync = 3; syncRegions() }
    onFrameSwapped: if (framesToSync > 0) { framesToSync -= 1; syncRegions() }
    function syncRegions() {
        LayerShell.setBlurRects(pillWin, [Qt.rect(0, 0, pill.width, pill.height)])
        LayerShell.setInputRect(pillWin, 0, 0, pill.width, pill.height)
    }

    Item {
        id: stage
        anchors.fill: parent

        Rectangle {
            id: pill
            objectName: "voicePill"
            width: parent.width
            height: Math.min(pillWin.maxHeight, Math.max(Tokens.voicePillMinHeight, row.implicitHeight + 2 * Tokens.voicePillPadY))
            radius: Tokens.voicePillRadius   // = glass.surfaces["shelf-voice"], so the blur corners match
            color: Tokens.voicePillFill
            border.width: 1
            border.color: Tokens.voicePillRim
            onHeightChanged: Qt.callLater(pillWin.syncRegions)

            SiriRim {
                anchors.fill: parent
                radius: pill.radius
                active: pillWin.listening || pillWin.vstate === "transcribing"
            }
            MouseArea {   // click while listening = send (same as releasing the keys); otherwise dismiss
                anchors.fill: parent
                onClicked: pillWin.listening ? Jarvis.stopListening(true) : Jarvis.dismissVoice()
            }

            Row {
                id: row
                x: Tokens.voicePillPadX
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 2 * Tokens.voicePillPadX
                spacing: Tokens.voicePillGap

                Item {   // level bars while listening, a glyph otherwise
                    id: glyphBox
                    width: Tokens.voicePillBars * Tokens.voicePillBarWidth + (Tokens.voicePillBars - 1) * Tokens.voicePillBarGap
                    height: Tokens.voicePillBarMax
                    anchors.verticalCenter: parent.verticalCenter
                    property real phase: 0
                    MotionAnimation on phase {
                        from: 0; to: 1; duration: Tokens.voicePillBarCycleMs; curve: "linear"
                        loops: Animation.Infinite; running: pillWin.listening && pillWin.visible && !Tokens.reduceMotion
                    }
                    Row {
                        visible: pillWin.listening
                        anchors.centerIn: parent
                        spacing: Tokens.voicePillBarGap
                        Repeater {
                            model: Tokens.voicePillBars
                            Rectangle {
                                required property int index
                                anchors.verticalCenter: parent.verticalCenter
                                width: Tokens.voicePillBarWidth
                                radius: width / 2
                                color: "white"
                                height: Tokens.voicePillBarMin + (Tokens.voicePillBarMax - Tokens.voicePillBarMin)
                                        * (0.5 + 0.5 * Math.sin(2 * Math.PI * (glyphBox.phase + index / Tokens.voicePillBars)))
                            }
                        }
                    }
                    SFSymbol {
                        visible: !pillWin.listening
                        anchors.centerIn: parent
                        name: pillWin.problem ? "mic" : pillWin.vstate === "heard" ? "jarvis" : "waveform"
                        color: pillWin.problem ? Tokens.jarvisWarn : "white"
                        pointSize: Tokens.voicePillGlyph
                    }
                }

                Text {
                    id: label
                    objectName: "voiceText"
                    width: row.width - glyphBox.width - row.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: pillWin.problem ? 4 : 3
                    elide: Text.ElideRight
                    textFormat: Text.StyledText
                    font: pillWin.problem ? Tokens.subheadlineStyleFont : Tokens.bodyStyleFont
                    color: pillWin.problem ? Tokens.voicePillHint : "white"
                    readonly property string suffix: " <font color=\"" + Tokens.voicePillSuffix + "\">– " + qsTr("Ask Jarvis") + "</font>"
                    function esc(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
                    text: {
                        switch (pillWin.vstate) {
                        case "listening":
                            return (Jarvis.voiceToggle ? qsTr("Listening… tap ⌥Space to send") : qsTr("Listening…")) + suffix
                        case "transcribing": return qsTr("…") + suffix
                        case "heard": return esc(Jarvis.voiceText) + suffix
                        default: return esc(Jarvis.voiceText)
                        }
                    }
                }
            }
        }
    }
}
