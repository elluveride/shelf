import QtQuick
import ShelfKit
import ShelfSettings

// Bluetooth through BlueZ (bluetoothctl): the power switch is real; paired devices are listed read-only.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property bool hasBt: SystemInfo.hasProgram("bluetoothctl")
    property bool available: false
    property bool on: false
    property var devices: []
    function refresh() {
        if (!hasBt) return
        SystemInfo.run("bluetoothctl", ["show"], (code, out) => {
            pane.available = code === 0 && out.indexOf("Controller") >= 0
            pane.on = /Powered:\s*yes/.test(out)
        })
        SystemInfo.run("bluetoothctl", ["devices", "Paired"], (code, out) => {
            const list = []
            for (const line of out.split("\n")) {
                const m = /^Device\s+(\S+)\s+(.+)$/.exec(line.trim())
                if (m) list.push({ mac: m[1], name: m[2] })
            }
            pane.devices = list
        })
    }
    Component.onCompleted: refresh()

    Group {
        SettingRow {
            header: true
            label: qsTr("Bluetooth")
            icon: "bluetooth"; iconColor: "blue"
            enabled: pane.available
            detail: pane.available ? qsTr("Connect to accessories you can use for activities such as streaming music, typing, and gaming.")
                                   : qsTr("No Bluetooth controller found (BlueZ isn't running or bluetoothctl isn't installed).")
            Switch {
                large: true
                checked: pane.on
                onToggled: (v) => SystemInfo.run("bluetoothctl", ["power", v ? "on" : "off"], () => pane.refresh())
            }
        }
    }
    SectionHeader { visible: pane.devices.length > 0; text: qsTr("My Devices") }
    Group {
        visible: pane.devices.length > 0
        Repeater {
            model: pane.devices
            SettingRow { required property var modelData; label: modelData.name; Text { text: modelData.mac; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary } }
        }
    }
}
