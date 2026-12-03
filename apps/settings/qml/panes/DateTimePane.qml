import QtQuick
import ShelfKit
import ShelfSettings

// General > Date & Time: what the system uses now (read-only; changing it needs timedatectl with admin rights).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property date now: new Date()
    Timer { interval: 1000; running: true; repeat: true; onTriggered: pane.now = new Date() }

    Group {
        SettingRow { label: qsTr("Date and time"); Text { text: pane.now.toLocaleString(Qt.locale(), Locale.LongFormat); font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Time zone"); Text { text: SystemInfo.timeZone; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("24-hour time"); enabled: false; Switch { checked: SystemInfo.locale().timeFormat === "24-hour" } }
        SettingRow { label: qsTr("Set time and date automatically"); enabled: false; Switch { checked: true } }
    }
}
