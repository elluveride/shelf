import QtQuick
import ShelfKit
import ShelfSettings

// Focus > Do Not Disturb. Both switches and the schedule are ShellSettings keys the shell follows live: while
// Do Not Disturb is on (manually or by schedule) banners and their sounds are held back and notifications go
// straight to Notification Center; critical ones still show. Control Center's Focus toggle edits the same key.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    readonly property var times: {
        const out = []
        for (let h = 0; h < 24; ++h)
            out.push({ value: (h < 10 ? "0" : "") + h + ":00",
                       text: Qt.formatTime(new Date(2000, 0, 1, h, 0), Qt.locale().timeFormat(Locale.ShortFormat)) })
        // a time set elsewhere (shell.conf by hand) still shows
        for (const t of [ShellSettings.focusScheduleFrom, ShellSettings.focusScheduleTo])
            if (!out.some((o) => o.value === t)) out.push({ value: t, text: t })
        return out
    }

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
                checked: ShellSettings.doNotDisturb
                onToggled: (v) => ShellSettings.doNotDisturb = v
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: ShellSettings.doNotDisturbActive && !ShellSettings.doNotDisturb
              ? qsTr("On now because of the schedule below.")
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
            PopupButton { options: pane.times; value: ShellSettings.focusScheduleFrom; onActivated: (v) => ShellSettings.focusScheduleFrom = v }
        }
        SettingRow {
            label: qsTr("To")
            enabled: ShellSettings.focusScheduleEnabled
            PopupButton { options: pane.times; value: ShellSettings.focusScheduleTo; onActivated: (v) => ShellSettings.focusScheduleTo = v }
        }
    }
    SectionHeader { text: qsTr("Allowed Notifications") }
    Group {
        TipRow {
            label: qsTr("Allowed People and Apps")
            reason: qsTr("Shelf's notification server has no per-app exceptions yet; only critical notifications get through.")
            Text { text: qsTr("Critical only"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
    }
}
