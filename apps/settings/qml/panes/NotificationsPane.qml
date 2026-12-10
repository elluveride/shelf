import QtQuick
import ShelfKit
import ShelfSettings

// Notifications: Shelf's notification server has no per-app settings yet, so these are shown disabled.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    Group {
        SettingRow {
            header: true
            label: qsTr("Notifications"); icon: "bell.badge.fill"; iconColor: "red"
            detail: qsTr("Customize when and how notifications appear. Every app may notify; Do Not Disturb lives in Control Center.")
        }
    }
    SectionHeader {
        text: qsTr("Notification Center")
        detail: qsTr("Notification Center shows your notifications in the top-right corner of your screen. You can show and hide Notification Center by clicking the clock in the menu bar.")
    }
    Group {
        SettingRow { label: qsTr("Show previews"); enabled: false; PopupButton { value: qsTr("When Unlocked") } }
        SettingRow { label: qsTr("Show Notifications:"); enabled: false }
        SettingRow { indent: 1; label: qsTr("when display is sleeping"); enabled: false; Switch { checked: false } }
        SettingRow { indent: 1; label: qsTr("when screen is locked"); enabled: false; Switch { checked: true } }
        SettingRow { indent: 1; label: qsTr("when mirroring or sharing the display"); enabled: false; PopupButton { value: qsTr("Notifications Off") } }
    }
    SectionHeader { text: qsTr("Application Notifications") }
    Group {
        SettingRow {
            label: qsTr("Banners, sounds and badges"); enabled: false
            detail: qsTr("Every app may notify; per-app settings aren't available yet.")
            Text { text: qsTr("Allowed"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
    }
}
