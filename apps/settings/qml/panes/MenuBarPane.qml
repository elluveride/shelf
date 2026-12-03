import QtQuick
import ShelfKit
import ShelfSettings

// Menu Bar: background and battery percentage are live shell settings.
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
    SectionHeader { text: qsTr("Menu Bar Controls") }
    Group {
        SettingRow {
            label: qsTr("Battery")
            icon: "battery.100"; iconColor: "green"
            detail: qsTr("Show percentage")
            Switch { checked: ShellSettings.batteryPercentage; onToggled: (v) => ShellSettings.batteryPercentage = v }
        }
        SettingRow { label: qsTr("Wi-Fi"); icon: "wifi"; iconColor: "blue"; enabled: false; Switch { checked: true } }
        SettingRow { label: qsTr("Bluetooth"); icon: "bluetooth"; iconColor: "blue"; enabled: false; Switch { checked: true } }
        SettingRow { label: qsTr("Spotlight"); icon: "magnifyingglass"; iconColor: "grey"; enabled: false; Switch { checked: true } }
    }
}
