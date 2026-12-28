import QtQuick
import ShelfKit

// A labelled text field in a settings sheet: "Password:" right-aligned in the label column, the field beside it.
Item {
    id: f
    property string label
    property string placeholder
    property bool secret: false
    property bool reveal: false
    property real labelWidth: Tokens.settingsWifiLabelWidth
    property alias text: input.text
    property alias inputName: input.objectName
    signal accepted()
    width: parent ? parent.width : 0
    height: Tokens.settingsWifiFieldHeight
    function focusInput() { input.forceActiveFocus(); input.selectAll() }
    Text {
        width: f.labelWidth
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        text: f.label
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    Rectangle {
        x: f.labelWidth + Tokens.settingsWifiLabelGap
        width: parent.width - x; height: parent.height
        radius: Tokens.filePanelFieldRadius
        color: Tokens.filePanelField
        border.width: input.activeFocus ? 2 : 1
        border.color: input.activeFocus ? Tokens.accent : Tokens.filePanelFieldStroke
        opacity: f.enabled ? 1 : Tokens.settingsDisabledOpacity
        TextInput {
            id: input
            x: Tokens.settingsJarvisFieldPadding; width: parent.width - 2 * x
            height: parent.height
            verticalAlignment: TextInput.AlignVCenter
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight
            selectedTextColor: color
            echoMode: f.secret && !f.reveal ? TextInput.Password : TextInput.Normal
            passwordCharacter: "\u2022"
            inputMethodHints: f.secret ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText : Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            selectByMouse: true
            activeFocusOnTab: true
            clip: true
            onAccepted: f.accepted()
            Text {
                visible: input.text === ""
                anchors.verticalCenter: parent.verticalCenter
                text: f.placeholder; font: Tokens.bodyFont; color: Tokens.labelTertiary
            }
        }
    }
}
