import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// Notifications > <app>: the options the shell's notification server applies to this app (ShellSettings
// NotificationApps/<key>): allow at all, alert style (None = straight to Notification Center, Banners go away,
// Alerts stay until dismissed), sound, keeping them in Notification Center, and previews.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    readonly property string key: paneId.slice(Panes.appPrefix.length)
    readonly property var app: {
        for (const a of ShellSettings.notificationApps)
            if (a.key === key) return a
        const p = ShellSettings.notificationPolicy(key)
        p.key = key
        p.name = Panes.appTitles[key] || key
        return p
    }
    function set(option, value) { ShellSettings.setNotificationAppOption(pane.key, option, value) }

    Group {
        SettingRow {
            label: qsTr("Allow notifications")
            detail: pane.app.name
            Switch { checked: pane.app.allow; onToggled: (v) => pane.set("allow", v) }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Alert style")
            enabled: pane.app.allow
            PopupButton {
                options: [{ value: "none", text: qsTr("None") }, { value: "banners", text: qsTr("Banners") },
                          { value: "alerts", text: qsTr("Alerts") }]
                value: pane.app.style
                onActivated: (v) => pane.set("style", v)
            }
        }
        SettingRow {
            label: qsTr("Show in Notification Center")
            enabled: pane.app.allow
            Switch { checked: pane.app.center; onToggled: (v) => pane.set("center", v) }
        }
        SettingRow {
            label: qsTr("Badge application icon")
            detail: qsTr("The red number on its Dock icon, for apps that send one.")
            enabled: pane.app.allow
            Switch { checked: pane.app.badges; onToggled: (v) => pane.set("badges", v) }
        }
        SettingRow {
            label: qsTr("Play sound for notifications")
            enabled: pane.app.allow
            Switch { checked: pane.app.sound; onToggled: (v) => pane.set("sound", v) }
        }
        SettingRow {
            label: qsTr("Show previews")
            enabled: pane.app.allow
            detail: ShellSettings.notificationPreviews === "never" ? qsTr("Previews are off for every app (Notifications > Show previews).") : ""
            PopupButton {
                options: [{ value: true, text: qsTr("Default") }, { value: false, text: qsTr("Never") }]
                value: pane.app.previews
                onActivated: (v) => pane.set("previews", v)
            }
        }
    }
    Group {
        visible: pane.key === "org.shelf.music"
        SettingRow {
            label: qsTr("When song changes")
            detail: qsTr("A banner with the new song's artwork, while Music isn't the app in front.")
            enabled: pane.app.allow
            Switch { checked: ShellSettings.songBanners; onToggled: (v) => ShellSettings.songBanners = v }
        }
    }
    FooterButtons {
        PushButton {
            text: qsTr("Forget App")
            onClicked: { ShellSettings.forgetNotificationApp(pane.key); pane.navigate("notifications") }
        }
    }
}
