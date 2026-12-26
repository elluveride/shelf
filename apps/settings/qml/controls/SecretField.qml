import QtQuick
import ShelfKit
import ShelfSettings

// SheetField for a new password. What is typed stays in the SecretInput (src/secretinput.h): there is no `text`, nothing to
// copy, and Users wipes it. Give `input` to Users.addUser() or Users.setPassword().
Item {
    id: f
    property string label
    property string placeholder
    property real labelWidth: Tokens.settingsWifiLabelWidth
    readonly property alias input: secret
    readonly property alias length: secret.length
    property alias inputName: secret.objectName
    width: parent ? parent.width : 0
    height: Tokens.settingsWifiFieldHeight
    function focusInput() { secret.forceActiveFocus() }
    function clear() { secret.clear() }
    Text {
        width: f.labelWidth
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        text: f.label
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    Rectangle {
        id: box
        x: f.labelWidth + Tokens.settingsWifiLabelGap
        width: parent.width - x; height: parent.height
        radius: Tokens.filePanelFieldRadius
        color: Tokens.filePanelField
        border.width: secret.activeFocus ? 2 : 1
        border.color: secret.activeFocus ? Tokens.accent : Tokens.filePanelFieldStroke
        opacity: f.enabled ? 1 : Tokens.settingsDisabledOpacity
        clip: true
        Item {   // the bullets, moved along when they are longer than the field
            id: dots
            readonly property real advance: bullet.advanceWidth("\u2022")
            readonly property real room: box.width - 2 * Tokens.settingsJarvisFieldPadding
            readonly property real caretX: advance * secret.cursor
            x: Tokens.settingsJarvisFieldPadding + Math.min(0, room - caretX - caret.width)
            height: parent.height
            FontMetrics { id: bullet; font: Tokens.bodyFont }
            Rectangle {
                visible: secret.allSelected
                anchors.verticalCenter: parent.verticalCenter
                width: dots.advance * secret.length; height: bullet.height
                color: Tokens.accent
            }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                Repeater {
                    model: secret.length
                    Text { width: dots.advance; text: "\u2022"; font: Tokens.bodyFont; color: secret.allSelected ? "white" : Tokens.labelPrimary }
                }
            }
            Rectangle {
                id: caret
                visible: secret.activeFocus && !secret.allSelected
                x: dots.caretX
                anchors.verticalCenter: parent.verticalCenter
                width: 1; height: bullet.height
                color: Tokens.labelPrimary
            }
        }
        Text {
            visible: secret.length === 0
            x: Tokens.settingsJarvisFieldPadding
            anchors.verticalCenter: parent.verticalCenter
            text: f.placeholder; font: Tokens.bodyFont; color: Tokens.labelTertiary
        }
        SecretInput {
            id: secret
            anchors.fill: parent
            Accessible.role: Accessible.EditableText
            Accessible.passwordEdit: true
            Accessible.editable: true
            Accessible.focusable: true
            Accessible.name: f.label.replace(/:$/, "")
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; onPressed: secret.forceActiveFocus() }
    }
}
