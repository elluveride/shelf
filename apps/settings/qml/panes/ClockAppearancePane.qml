import QtQuick
import ShelfKit
import ShelfSettings

Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    SectionHeader { text: qsTr("Clock Appearance"); first: true }
    Group {
        SettingRow {
            label: qsTr("Show large clock")
            detail: qsTr("When off, the date and time move to the upper-right corner.")
            Switch {
                checked: ShellSettings.lockScreenClockVisible
                onToggled: (value) => ShellSettings.lockScreenClockVisible = value
            }
        }
        SettingRow {
            label: qsTr("Weight")
            PopupButton {
                options: [
                    { value: "light", text: qsTr("Light") },
                    { value: "regular", text: qsTr("Regular") },
                    { value: "medium", text: qsTr("Medium") },
                    { value: "semibold", text: qsTr("Semibold") },
                    { value: "bold", text: qsTr("Bold") }
                ]
                value: ShellSettings.lockScreenClockWeight
                onActivated: (value) => ShellSettings.lockScreenClockWeight = value
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Clock settings currently apply to the lock screen; the login window uses its own defaults.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
