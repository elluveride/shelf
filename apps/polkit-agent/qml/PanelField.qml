import QtQuick
import ShelfKit

// A macOS text field (rounded, hairline stroke, accent ring while focused) for the authentication alert.
Rectangle {
    id: f
    property alias text: input.text
    property string placeholder
    property bool secret: false
    property bool readOnly: false
    signal accepted()
    implicitHeight: Tokens.filePanelFieldHeight
    height: implicitHeight
    radius: Tokens.filePanelFieldRadius
    color: readOnly ? "transparent" : Tokens.filePanelField
    border.width: readOnly ? 1 : input.activeFocus ? 2 : 1
    border.color: input.activeFocus && !readOnly ? Tokens.accent : Tokens.filePanelFieldStroke
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    function focusInput() { input.forceActiveFocus() }
    TextInput {
        id: input
        x: 8; width: parent.width - 16
        anchors.verticalCenter: parent.verticalCenter
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
        selectionColor: Tokens.textHighlight
        selectedTextColor: color
        echoMode: f.secret ? TextInput.Password : TextInput.Normal
        passwordCharacter: "\u2022"
        readOnly: f.readOnly
        clip: true
        focus: !f.readOnly
        onAccepted: f.accepted()
        Text {
            visible: input.text === ""
            text: f.placeholder
            font: Tokens.bodyFont
            color: Tokens.labelTertiary
        }
    }
}
