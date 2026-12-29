import QtQuick
import ShelfKit
import ShelfSettings

// General > Date & Time: what the system uses now, and whether the network sets the clock (NetworkTime).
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
        SettingRow {
            label: qsTr("24-hour time")
            detail: qsTr("In the menu bar and Notification Center. Other apps follow Language & Region.")
            Switch { checked: ShellSettings.clock24h; onToggled: (v) => ShellSettings.clock24h = v }
        }
        SettingRow {
            label: qsTr("Set time and date automatically")
            enabled: NetworkTime.available && !NetworkTime.busy
            detail: NetworkTime.problem !== "" ? NetworkTime.problem : NetworkTime.busy ? qsTr("Waiting for an administrator\u2019s password\u2026")
                  : NetworkTime.available ? qsTr("Changing this asks for an administrator\u2019s password.") : qsTr("This computer has no service that sets the clock from the network.")
            Switch { checked: NetworkTime.on; onToggled: (v) => NetworkTime.set(v) }
        }
    }
}
