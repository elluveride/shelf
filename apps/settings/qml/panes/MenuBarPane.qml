import QtQuick
import ShelfKit
import ShelfSettings

// Menu Bar (Golden Gate merges Control Center's settings in here): background, the Control Gallery suggestions, and
// Menu Bar Controls, i.e. which status items the menu bar shows (ShellSettings.menuBarHidden, live). "Add Controls…"
// opens Control Center in edit mode with its controls gallery (org.shelf.Shell.EditControlCenter).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    // macOS's Clock Options… sheet; "24-hour time" is also in General > Date & Time
    PaneSheet {
        id: clockOptions
        title: qsTr("Clock Options")
        cancelText: ""
        onAccepted: open = false
        Group {
            SettingRow {
                label: qsTr("Show date")
                Switch { objectName: "clockDate"; checked: ShellSettings.clockDate; onToggled: (v) => ShellSettings.clockDate = v }
            }
            SettingRow {
                label: qsTr("Show the day of the week")
                Switch { objectName: "clockDay"; checked: ShellSettings.clockDay; onToggled: (v) => ShellSettings.clockDay = v }
            }
        }
        Group {
            SettingRow {
                label: qsTr("Use a 24-hour clock")
                Switch { objectName: "clock24h"; checked: ShellSettings.clock24h; onToggled: (v) => ShellSettings.clock24h = v }
            }
            SettingRow {
                label: qsTr("Show AM/PM")
                enabled: !ShellSettings.clock24h
                Switch { objectName: "clockAmPm"; checked: ShellSettings.clockAmPm; onToggled: (v) => ShellSettings.clockAmPm = v }
            }
            SettingRow {
                label: qsTr("Display the time with seconds")
                Switch { objectName: "clockSeconds"; checked: ShellSettings.clockSeconds; onToggled: (v) => ShellSettings.clockSeconds = v }
            }
        }
    }

    Group {
        SettingRow {   // Never and On Desktop Only: full-screen windows begin under the bar
            label: qsTr("Automatically hide and show the menu bar")
            PopupButton {
                objectName: "menuBarAutohide"
                options: [{ value: "always", text: qsTr("Always") }, { value: "desktop", text: qsTr("On Desktop Only") },
                          { value: "fullscreen", text: qsTr("In Full Screen Only") }, { value: "never", text: qsTr("Never") }]
                value: ShellSettings.menuBarAutohide
                onActivated: (v) => ShellSettings.menuBarAutohide = v
            }
        }
        SettingRow {
            label: qsTr("Show menu bar background")
            Switch { checked: ShellSettings.menuBarBackground; onToggled: (v) => ShellSettings.menuBarBackground = v }
        }
        SettingRow {
            label: qsTr("Show an arrow for items that don't fit")
            detail: qsTr("When off, menu bar items without room are hidden. Shelf's own stay in Control Center.")
            Switch { objectName: "menuBarChevron"; checked: ShellSettings.menuBarChevron; onToggled: (v) => ShellSettings.menuBarChevron = v }
        }
        SettingRow {   // Apple menu > Recent Items: how many applications / documents each
            label: qsTr("Recent documents, applications, and servers")
            PopupButton {
                objectName: "recentItemsCount"
                options: [{ value: 0, text: qsTr("None") }, { value: 5, text: "5" }, { value: 10, text: "10" },
                          { value: 15, text: "15" }, { value: 20, text: "20" }, { value: 30, text: "30" },
                          { value: 50, text: "50" }]
                value: ShellSettings.recentItemsCount
                onActivated: (v) => ShellSettings.recentItemsCount = v
            }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Show suggestions in Control Gallery")
            Switch { checked: ShellSettings.controlGallerySuggestions; onToggled: (v) => ShellSettings.controlGallerySuggestions = v }
        }
    }
    SectionHeader {
        text: qsTr("Menu Bar Controls")
        detail: qsTr("System controls can appear in both Control Center and the menu bar.")
    }
    Group {
        SettingRow {
            checkHidden: true; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Clock"); icon: "clock"; iconColor: "grey"; iconSizeOverride: Tokens.settingsIconSize
            PushButton { text: qsTr("Clock Options…"); onClicked: clockOptions.open = true }
        }
        Repeater {
            model: [
                { id: "spotlight", label: qsTr("Spotlight"), icon: "magnifyingglass", tint: "grey" },
                { id: "wifi", label: qsTr("Wi-Fi"), icon: "wifi", tint: "blue" },
                { id: "battery", label: qsTr("Battery"), icon: "battery.100", tint: "green", battery: true },
                { id: "focus", label: qsTr("Focus"), icon: "moon.fill", tint: "indigo", focus: true },
                { id: "users", label: qsTr("Fast User Switching"), icon: "person.2.fill", tint: "blue", users: true },
                { id: "input", label: qsTr("Input Menu"), icon: "keyboard", tint: "grey", input: true },
                { id: "jarvis", label: qsTr("Jarvis"), icon: "jarvis", tint: "indigo" }
            ].filter((c) => !ShellSettings.onlyPresent || !(c.battery && !SystemInfo.hasBattery))
            SettingRow {
                id: control
                required property var modelData
                checkable: true; minHeight: Tokens.settingsControlsRowHeight
                checked: !ShellSettings.menuBarHidden.includes(modelData.id)
                onCheckToggled: (v) => ShellSettings.setMenuBarShown(modelData.id, v)
                label: modelData.label; icon: modelData.icon; iconColor: modelData.tint; iconSizeOverride: Tokens.settingsIconSize
                detail: modelData.battery ? (SystemInfo.hasBattery ? qsTr("Show percentage") : qsTr("Shown when this computer has a battery"))
                      : modelData.users && Users.users.length < 2 ? qsTr("Shown when this computer has a second user")
                      : modelData.input && KeyboardSettings.inputSources.length < 2 ? qsTr("Shown with two or more input sources") : ""
                Switch {
                    visible: !!control.modelData.battery && SystemInfo.hasBattery
                    checked: ShellSettings.batteryPercentage
                    onToggled: (v) => ShellSettings.batteryPercentage = v
                }
                Text {
                    visible: !!control.modelData.focus
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    text: qsTr("Show When Active"); font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
            }
        }
        SettingRow {
            checkHidden: true; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Control Center"); icon: "switch.2"; iconColor: "grey"; iconSizeOverride: Tokens.settingsIconSize
            PushButton {
                text: qsTr("Add Controls…")
                onClicked: SystemInfo.run("gdbus", ["call", "--session", "--timeout", "3", "--dest", "org.shelf.Shell", "--object-path", "/Shell",
                                                    "--method", "org.shelf.Shell.EditControlCenter"], null)
            }
        }
    }
}
