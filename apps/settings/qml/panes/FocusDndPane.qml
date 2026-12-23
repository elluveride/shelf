import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// Focus > Do Not Disturb. Both switches and the schedule are ShellSettings keys the shell follows live: while
// Do Not Disturb is on (manually or by schedule) banners and their sounds are held back and notifications go
// straight to Notification Center; critical ones and allowed apps still show. Control Center edits the same keys.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    function times(also) { return Panes.hours(also, Qt.locale().timeFormat(Locale.ShortFormat)) }

    Group {
        Item {
            width: parent.width
            height: 64
            PaneIcon {
                id: moon
                x: Tokens.settingsGroupPadding; anchors.verticalCenter: parent.verticalCenter
                size: Tokens.settingsHeroCardIcon + 10; symbol: "moon.fill"; tint: "indigo"
            }
            Text {
                anchors { left: moon.right; leftMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                text: qsTr("Do Not Disturb"); font: Tokens.title3StyleEmphasizedFont; color: Tokens.labelPrimary
            }
            Switch {
                anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                objectName: "dndOn"
                checked: ShellSettings.doNotDisturbActive
                onToggled: (v) => ShellSettings.setActiveFocus(v ? "dnd" : "")
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: ShellSettings.doNotDisturbActive && !ShellSettings.doNotDisturb
              ? qsTr("On now because of the schedule below. Turning it off lasts until the schedule starts it again.")
              : qsTr("Notifications are held in Notification Center without banners or sounds. Critical alerts still show.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
    SectionHeader { text: qsTr("Set a Schedule") }
    Group {
        SettingRow {
            label: qsTr("Turn on automatically every day")
            Switch { checked: ShellSettings.focusScheduleEnabled; onToggled: (v) => ShellSettings.focusScheduleEnabled = v }
        }
        SettingRow {
            label: qsTr("From")
            enabled: ShellSettings.focusScheduleEnabled
            PopupButton { options: pane.times(ShellSettings.focusScheduleFrom); value: ShellSettings.focusScheduleFrom; onActivated: (v) => ShellSettings.focusScheduleFrom = v }
        }
        SettingRow {
            label: qsTr("To")
            enabled: ShellSettings.focusScheduleEnabled
            PopupButton { options: pane.times(ShellSettings.focusScheduleTo); value: ShellSettings.focusScheduleTo; onActivated: (v) => ShellSettings.focusScheduleTo = v }
        }
    }
    FocusApps { focusId: "dnd" }
}
