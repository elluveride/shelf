import QtQuick
import ShelfKit
import ShelfSettings

Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    SectionHeader { text: qsTr("Lock Screen"); first: true }
    Group {
        SettingRow {
            label: qsTr("Show message when locked")
            detail: qsTr("Show a short message to people trying to log in while your Mac is locked.")
            Switch {
                checked: ShellSettings.lockScreenMessageEnabled
                onToggled: (value) => ShellSettings.lockScreenMessageEnabled = value
            }
        }
        SettingRow {
            label: qsTr("Message")
            enabled: ShellSettings.lockScreenMessageEnabled
            Item {
                width: 260
                height: 32
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.controlRadius
                    color: Tokens.settingsControl
                    border.width: 1
                    border.color: Tokens.separator
                    opacity: messageField.enabled ? 1 : 0.5
                }
                TextInput {
                    id: messageField
                    anchors { left: parent.left; right: parent.right; leftMargin: 9; rightMargin: 9; verticalCenter: parent.verticalCenter }
                    maximumLength: 120
                    text: ShellSettings.lockScreenMessage
                    enabled: ShellSettings.lockScreenMessageEnabled
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                    clip: true
                    selectByMouse: true
                    onEditingFinished: ShellSettings.lockScreenMessage = text
                    Text {
                        visible: !messageField.text.length
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Type a message")
                        font: messageField.font
                        color: Tokens.labelTertiary
                    }
                }
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("The message appears in the locked-session login window. A short contact message can help someone return a misplaced computer; do not include sensitive information.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
