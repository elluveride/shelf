import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit

// The controls. The surface takes no keyboard unless Keys is on, so typing goes on in the app that is being compared.
Window {
    id: win
    width: 316
    height: body.implicitHeight + 24
    color: "transparent"
    title: "overlay panel"
    visible: false
    opacity: 1
    property bool choosing: Overlay.name === ""

    Rectangle {
        id: card
        anchors.fill: parent
        visible: Overlay.panel
        radius: 16
        color: Qt.rgba(0.11, 0.11, 0.12, 0.94)
        border.color: Qt.rgba(1, 1, 1, 0.18)
        focus: true
        Keys.onPressed: (e) => {
            const far = e.modifiers & Qt.ShiftModifier ? 10 : 1
            const step = { [Qt.Key_Left]: [-far, 0], [Qt.Key_Right]: [far, 0], [Qt.Key_Up]: [0, -far], [Qt.Key_Down]: [0, far] }[e.key]
            if (step) Overlay.command("--nudge " + step[0] + "," + step[1])
            else if (e.key === Qt.Key_Plus || e.key === Qt.Key_Equal) Overlay.command("--grow 0.001")
            else if (e.key === Qt.Key_Minus) Overlay.command("--grow -0.001")
            else if (e.key === Qt.Key_D) Overlay.command("--mode " + (Overlay.mode === "difference" ? "blend" : "difference"))
            else if (e.key === Qt.Key_B) Overlay.command("--mode " + (Overlay.mode === "blink" ? "blend" : "blink"))
            else if (e.key === Qt.Key_Space) Overlay.command(Overlay.shown ? "--hide" : "--show")
            else if (e.key === Qt.Key_Escape) Overlay.keys = false
            else return
            e.accepted = true
        }

        Column {
            id: body
            x: 14; y: 12
            width: parent.width - 28
            spacing: 9

            Row {
                width: parent.width
                spacing: 6
                PanelButton { symbol: "chevron.left"; onUsed: Overlay.step(-1) }
                PanelButton {
                    width: parent.width - 4 * 34; text: ""
                    on: win.choosing
                    onUsed: win.choosing = !win.choosing
                    Text {
                        anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                        verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideMiddle
                        text: Overlay.name === "" ? qsTr("Choose a still") : Overlay.name
                        color: "white"; font: Tokens.subheadlineStyleEmphasizedFont
                    }
                }
                PanelButton { symbol: "chevron.right"; onUsed: Overlay.step(1) }
                PanelButton { symbol: "arrow.up.left.and.arrow.down.right"; onUsed: Overlay.corner = (Overlay.corner + 1) % 4 }
                PanelButton { symbol: "xmark"; onUsed: Overlay.close() }
            }
            ListView {
                visible: win.choosing
                width: parent.width; height: visible ? 260 : 0
                clip: true
                model: Overlay.stills
                boundsBehavior: Flickable.StopAtBounds
                C.ScrollBar.vertical: C.ScrollBar {}
                delegate: Rectangle {
                    required property string modelData
                    width: ListView.view.width; height: 22; radius: 6
                    color: modelData === Overlay.name ? Tokens.accent : pick.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : "transparent"
                    Text { x: 8; width: parent.width - 16; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideMiddle
                           text: parent.modelData; color: "white"; font: Tokens.subheadlineStyleFont }
                    MouseArea { id: pick; anchors.fill: parent; hoverEnabled: true
                                onClicked: { Overlay.choose(parent.modelData); win.choosing = false } }
                }
            }
            Row {
                spacing: 6
                PanelButton { text: qsTr("Blend"); on: Overlay.mode === "blend"; onUsed: Overlay.command("--mode blend") }
                PanelButton { text: qsTr("Difference"); on: Overlay.mode === "difference"; onUsed: Overlay.command("--mode difference") }
                PanelButton { text: qsTr("Blink"); on: Overlay.mode === "blink"; onUsed: Overlay.command("--mode blink") }
                PanelButton { text: Overlay.shown ? qsTr("Hide") : qsTr("Show"); on: !Overlay.shown; onUsed: Overlay.command(Overlay.shown ? "--hide" : "--show") }
            }
            Row {
                spacing: 8
                Text { width: 78; anchors.verticalCenter: parent.verticalCenter; color: "white"; font: Tokens.subheadlineStyleFont
                       text: Overlay.mode === "difference" ? qsTr("Gain %1×").arg(Overlay.gain) : qsTr("Opacity %1 %").arg(Math.round(100 * Overlay.strength)) }
                C.Slider {
                    width: body.width - 86; height: 24
                    from: 0; to: 1
                    value: Overlay.mode === "difference" ? (Overlay.gain - 1) / 15 : Overlay.strength
                    onMoved: Overlay.mode === "difference" ? Overlay.gain = 1 + Math.round(15 * value) : Overlay.strength = value
                }
            }
            Row {
                spacing: 6
                PanelButton { symbol: "chevron.left"; repeats: true; onUsed: Overlay.command("--nudge -1,0") }
                PanelButton { symbol: "chevron.right"; repeats: true; onUsed: Overlay.command("--nudge 1,0") }
                PanelButton { symbol: "chevron.up"; repeats: true; onUsed: Overlay.command("--nudge 0,-1") }
                PanelButton { symbol: "chevron.down"; repeats: true; onUsed: Overlay.command("--nudge 0,1") }
                Text { width: 76; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignHCenter; color: "white"
                       font: Tokens.subheadlineStyleFont; text: Overlay.nudge.x + ", " + Overlay.nudge.y + " px" }
                PanelButton { text: qsTr("Keys"); on: Overlay.keys; onUsed: { Overlay.keys = !Overlay.keys; card.forceActiveFocus() } }
            }
            Row {
                spacing: 6
                PanelButton { text: "−"; repeats: true; onUsed: Overlay.command("--grow -0.001") }
                PanelButton { text: "+"; repeats: true; onUsed: Overlay.command("--grow 0.001") }
                PanelButton { text: "1:1"; on: Overlay.scale === 1; onUsed: Overlay.command("--scale 1") }
                PanelButton { text: qsTr("Fit"); onUsed: Overlay.command("--scale fit") }
                Text { anchors.verticalCenter: parent.verticalCenter; color: "white"; font: Tokens.subheadlineStyleFont
                       text: qsTr("Size %1 %").arg((100 * Overlay.scale).toFixed(1)) }
            }
            Row {   // which edges of still and display lie together
                spacing: 10
                Text { anchors.verticalCenter: parent.verticalCenter; color: "white"; font: Tokens.subheadlineStyleFont; text: qsTr("Aligned at") }
                Grid {
                    columns: 3; spacing: 4
                    Repeater {
                        model: ["top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom", "bottom-right"]
                        Rectangle {
                            required property string modelData
                            width: 26; height: 13; radius: 4
                            color: modelData === Overlay.anchor ? Tokens.accent : Qt.rgba(1, 1, 1, spot.containsMouse ? 0.26 : 0.14)
                            MouseArea { id: spot; anchors.fill: parent; hoverEnabled: true; onClicked: Overlay.command("--anchor " + parent.modelData) }
                        }
                    }
                }
            }
            Text {
                visible: Overlay.mode === "difference" && text !== ""
                width: parent.width; wrapMode: Text.WordWrap
                text: Overlay.result; color: Qt.rgba(1, 1, 1, 0.75); font: Tokens.subheadlineStyleFont
            }
        }
    }
}
