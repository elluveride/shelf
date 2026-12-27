import QtQuick
import ShelfKit
import ShelfShell

// The password field that unfolds under a Wi-Fi network in Control Center (macOS 26/27): field, Show Password,
// Cancel / Join. A refused password brings it back with a red line. Esc = Cancel, Return = Join.
Item {
    id: f
    property string ssid
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    readonly property string error: ControlDetails.joinErrorSsid === ssid ? ControlDetails.joinError : ""
    readonly property bool joining: ControlDetails.joiningSsid !== ""
    readonly property bool canJoin: input.text !== "" && !joining
    signal closed()   // the keyboard goes back to Control Center
    height: col.y + col.height + Tokens.ccDetailJoinBottom

    function join() { if (canJoin) ControlDetails.joinWifi(ssid, input.text) }
    function cancel() { ControlDetails.passwordSsid = "" }
    Component.onCompleted: input.forceActiveFocus()
    Component.onDestruction: f.closed()
    onErrorChanged: if (error !== "") { input.selectAll(); input.forceActiveFocus() }

    Column {
        id: col
        x: Tokens.ccDetailRowIcon + Tokens.ccDetailRowGap
        y: Tokens.ccDetailFieldGap
        width: parent.width - x
        spacing: Tokens.ccDetailFieldGap
        Rectangle {
            width: parent.width; height: Tokens.ccDetailFieldHeight
            radius: Tokens.ccDetailFieldRadius
            color: Tokens.ccTrackEmpty
            border.width: 1
            border.color: input.activeFocus ? Tokens.accent : Tokens.ccRim
            TextInput {
                id: input
                objectName: "ccWifiPassword"
                x: Tokens.ccDetailFieldGap; width: parent.width - 2 * x
                anchors.verticalCenter: parent.verticalCenter
                clip: true
                font: Tokens.bodyFont
                color: f.ink
                selectionColor: Tokens.textHighlight; selectedTextColor: color
                echoMode: show.checked ? TextInput.Normal : TextInput.Password
                passwordCharacter: "\u2022"
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                enabled: !f.joining
                onAccepted: f.join()
                Keys.onEscapePressed: f.cancel()
                Text { visible: input.text === ""; text: qsTr("Password"); font: Tokens.bodyFont; color: f.ink2 }
            }
        }
        Text {
            objectName: "ccWifiError"
            visible: f.error !== ""
            width: parent.width
            text: f.error
            font: Tokens.footnoteStyleEmphasizedFont
            color: Tokens.portalDialogError
            wrapMode: Text.Wrap
        }
        Item {   // Show Password
            id: show
            objectName: "ccWifiShowPassword"
            property bool checked: false
            width: box.width + Tokens.netAlertCheckGap + label.implicitWidth
            height: Math.max(box.height, label.implicitHeight)
            Rectangle {
                id: box
                anchors.verticalCenter: parent.verticalCenter
                width: Tokens.netAlertCheckSize; height: width
                radius: Tokens.netAlertCheckRadius
                color: show.checked ? Tokens.accent : Tokens.ccTrackEmpty
                border.width: show.checked ? 0 : 1
                border.color: Tokens.ccRim
                SFSymbol { anchors.centerIn: parent; visible: show.checked; name: "checkmark"; pointSize: box.width * 0.62; color: "white" }
            }
            Text {
                id: label
                anchors { left: box.right; leftMargin: Tokens.netAlertCheckGap; verticalCenter: parent.verticalCenter }
                text: qsTr("Show password"); font: Tokens.bodyFont; color: f.ink
            }
            TapHandler { onTapped: show.checked = !show.checked }
        }
        Row {
            anchors.right: parent.right
            spacing: Tokens.ccDetailFieldGap
            Repeater {
                model: [{ text: qsTr("Cancel"), join: false }, { text: qsTr("Join"), join: true }]
                Rectangle {
                    required property var modelData
                    objectName: modelData.join ? "ccWifiJoin" : "ccWifiCancel"
                    readonly property bool lit: modelData.join && f.canJoin
                    width: Tokens.ccDetailJoinButtonWidth; height: Tokens.ccDetailJoinButtonHeight; radius: height / 2
                    color: lit ? Tokens.accent : Tokens.ccTrackEmpty
                    opacity: modelData.join && !f.canJoin ? 0.6 : 1
                    Text { anchors.centerIn: parent; text: parent.modelData.text; font: Tokens.bodyFont; color: f.ink }
                    TapHandler { onTapped: parent.modelData.join ? f.join() : f.cancel() }
                }
            }
        }
    }
}
