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
    // the real NTP state (read-only)
    property string ntp: ""
    Component.onCompleted: if (SystemInfo.hasProgram("timedatectl"))
        SystemInfo.run("timedatectl", ["show", "-p", "NTP", "--value"], (code, out) => { if (code === 0) pane.ntp = out.trim() })

    Group {
        SettingRow { label: qsTr("Date and time"); Text { text: pane.now.toLocaleString(Qt.locale(), Locale.LongFormat); font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Time zone"); Text { text: SystemInfo.timeZone; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow {
            label: qsTr("24-hour time")
            detail: qsTr("In the menu bar and Notification Center. Other apps follow Language & Region.")
            Switch { checked: ShellSettings.clock24h; onToggled: (v) => ShellSettings.clock24h = v }
        }
        TipRow {
            label: qsTr("Set time and date automatically")
            detail: pane.ntp === "" ? "" : pane.ntp === "yes" ? qsTr("On (systemd-timesyncd)") : qsTr("Off")
            reason: qsTr("Turning network time on or off (timedatectl set-ntp) needs administrator rights.")
            Switch { checked: pane.ntp !== "no" }
        }
    }
}
