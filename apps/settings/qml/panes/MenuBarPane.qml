import QtQuick
import ShelfKit
import ShelfSettings

// Menu Bar: background and battery percentage are live shell settings; the rest mirrors macOS 27 but stays
// disabled until the shell can hide/show those items.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    Group {
        SettingRow { label: qsTr("Automatically hide and show the menu bar"); enabled: false; PopupButton { value: qsTr("Never") } }
        SettingRow {
            label: qsTr("Show menu bar background")
            Switch { checked: ShellSettings.menuBarBackground; onToggled: (v) => ShellSettings.menuBarBackground = v }
        }
        SettingRow { label: qsTr("Recent documents, applications, and servers"); enabled: false; PopupButton { value: "10" } }
    }
    Group {
        SettingRow { label: qsTr("Show suggestions in Control Gallery"); enabled: false; Switch { checked: true } }
    }
    SectionHeader {
        text: qsTr("Menu Bar Controls")
        detail: qsTr("System controls can appear in both Control Center and the menu bar.")
    }
    Group {
        SettingRow {
            checkHidden: true; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Clock"); icon: "clock"; iconColor: "grey"; iconSizeOverride: Tokens.settingsIconSize
            PushButton { text: qsTr("Clock Options…"); onClicked: pane.navigate("wallpaper/clock") }
        }
        SettingRow {
            checkable: true; checked: true; enabled: false; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Spotlight"); icon: "magnifyingglass"; iconColor: "grey"; iconSizeOverride: Tokens.settingsIconSize
        }
        SettingRow {
            checkable: true; checked: true; enabled: false; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Wi-Fi"); icon: "wifi"; iconColor: "blue"; iconSizeOverride: Tokens.settingsIconSize
        }
        SettingRow {
            checkable: true; checked: true; enabled: false; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Bluetooth"); icon: "bluetooth"; iconColor: "blue"; iconSizeOverride: Tokens.settingsIconSize
        }
        SettingRow {
            checkable: true; checked: true; checkEnabled: false; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Battery"); icon: "battery.100"; iconColor: "green"; iconSizeOverride: Tokens.settingsIconSize
            detail: qsTr("Show percentage")
            // the battery item itself always shows; its percentage is the live setting
            Switch { checked: ShellSettings.batteryPercentage; onToggled: (v) => ShellSettings.batteryPercentage = v }
        }
        SettingRow {
            checkable: true; checked: true; enabled: false; minHeight: Tokens.settingsControlsRowHeight
            label: qsTr("Focus"); icon: "moon.fill"; iconColor: "indigo"; iconSizeOverride: Tokens.settingsIconSize
            PopupButton { value: qsTr("Show When Active") }
        }
    }
}
