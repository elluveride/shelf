import QtQuick
import ShelfKit
import ShelfSettings

// Network: interfaces and addresses from `ip -brief address` (read-only).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property var links: []
    Component.onCompleted: if (SystemInfo.hasProgram("ip")) SystemInfo.run("ip", ["-brief", "address"], (code, out) => {
        const list = []
        for (const line of out.split("\n")) {
            const f = line.trim().split(/\s+/)
            if (f.length >= 2 && f[0] !== "lo")
                list.push({ name: f[0], state: f[1], addr: f.slice(2).filter(a => a.indexOf(".") >= 0).join(", ") })
        }
        pane.links = list
    })

    Group {
        Repeater {
            model: pane.links
            SettingRow {
                required property var modelData
                label: modelData.name
                icon: modelData.name.startsWith("w") ? "wifi" : "globe"
                iconColor: modelData.state === "UP" ? "blue" : "grey"
                detail: modelData.state === "UP" ? qsTr("Connected") : qsTr("Not connected")
                Text { text: modelData.addr; font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
    Group {
        SettingRow { label: qsTr("Firewall"); enabled: false; PopupButton { value: qsTr("Inactive") } }
        SettingRow { label: qsTr("VPN"); enabled: false; PopupButton { value: qsTr("Not Configured") } }
    }
}
