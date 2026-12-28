import QtQuick
import ShelfKit

// A macOS text field (rounded, hairline stroke, accent ring while focused) for shelf-net-agent's alerts.
Rectangle {
    id: f
    property alias text: input.text
    property string placeholder
    property bool secret: false
    property bool reveal: false     // "Show password"
    property bool numeric: false
    property bool readOnly: false
    property alias inputName: input.objectName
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
        echoMode: f.secret && !f.reveal ? TextInput.Password : TextInput.Normal
        passwordCharacter: "\u2022"
        inputMethodHints: f.numeric ? Qt.ImhDigitsOnly : (f.secret ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText : Qt.ImhNone)
        validator: f.numeric ? digits : null
        readOnly: f.readOnly
        clip: true
        focus: !f.readOnly
        onAccepted: f.accepted()
        RegularExpressionValidator { id: digits; regularExpression: /[0-9]{0,6}/ }
        Text {
            visible: input.text === ""
            text: f.placeholder
            font: Tokens.bodyFont
            color: Tokens.labelTertiary
        }
    }
}
