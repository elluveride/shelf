import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// Notifications: the preview mode and the per-app list are ShellSettings keys the shell's notification server
// follows (shell/backend/notifications.cpp). Apps appear here once they have sent a notification.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    function summary(app) {
        if (!app.allow) return qsTr("Off")
        const parts = []
        if (app.style !== "none") parts.push(app.style === "alerts" ? qsTr("Alerts") : qsTr("Banners"))
        if (app.sound) parts.push(qsTr("Sounds"))
        if (app.center) parts.push(qsTr("Notification Center"))
        return parts.length ? parts.join(", ") : qsTr("Deliver Quietly")
    }

    Group {
        SettingRow {
            header: true
            label: qsTr("Notifications"); icon: "bell.badge.fill"; iconColor: "red"
            detail: qsTr("Customize when and how notifications appear. Do Not Disturb lives in Control Center and Focus.")
        }
    }
    SectionHeader {
        text: qsTr("Notification Center")
        detail: qsTr("Notification Center shows your notifications in the top-right corner of your screen. You can show and hide Notification Center by clicking the clock in the menu bar.")
    }
    Group {
        SettingRow {
            label: qsTr("Show previews")
            PopupButton {
                options: [{ value: "always", text: qsTr("Always") }, { value: "unlocked", text: qsTr("When Unlocked") },
                          { value: "never", text: qsTr("Never") }]
                value: ShellSettings.notificationPreviews
                onActivated: (v) => ShellSettings.notificationPreviews = v
            }
        }
        SettingRow { label: qsTr("Show Notifications:") }
        SettingRow {
            indent: 1; label: qsTr("when display is sleeping")
            detail: ShellSettings.notificationsWhenAsleep ? qsTr("A new one lights the display up for a few seconds.") : ""
            Switch {
                objectName: "whenAsleep"
                checked: ShellSettings.notificationsWhenAsleep
                onToggled: (v) => ShellSettings.notificationsWhenAsleep = v
            }
        }
        SettingRow {
            indent: 1; label: qsTr("when screen is locked")
            detail: ShellSettings.notificationsWhenLocked && ShellSettings.notificationPreviews !== "always"
                    ? qsTr("Only the app's name shows there (Show previews).") : ""
            Switch {
                checked: ShellSettings.notificationsWhenLocked
                onToggled: (v) => ShellSettings.notificationsWhenLocked = v
            }
        }
        SettingRow {
            indent: 1; label: qsTr("when mirroring or sharing the display")
            detail: ShellSettings.notificationsWhenSharing ? "" : qsTr("Also while the screen is recorded. They wait in Notification Center.")
            PopupButton {
                options: [{ value: true, text: qsTr("Notifications On") }, { value: false, text: qsTr("Notifications Off") }]
                value: ShellSettings.notificationsWhenSharing
                onActivated: (v) => ShellSettings.notificationsWhenSharing = v
            }
        }
    }
    SectionHeader { text: qsTr("Application Notifications") }
    Group {
        SettingRow {
            visible: ShellSettings.notificationApps.length === 0
            label: qsTr("No apps have sent notifications yet")
            detail: qsTr("Apps appear here after their first notification.")
            enabled: false
        }
        Repeater {
            model: ShellSettings.notificationApps
            LinkRow {
                id: appRow
                required property var modelData
                required property int index
                topSeparator: index > 0
                label: modelData.name
                detail: pane.summary(modelData)
                target: Panes.appPrefix + modelData.key
                onOpen: (t) => { Panes.appTitles[appRow.modelData.key] = appRow.modelData.name; pane.navigate(t) }
            }
        }
    }
}
