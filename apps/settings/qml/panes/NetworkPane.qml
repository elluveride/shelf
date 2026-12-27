import QtQuick
import ShelfKit
import ShelfSettings

// Network: one box per interface with its state (from `ip -brief address`, read-only) like Golden Gate's service
// list, then the Firewall box (disabled until Shelf manages a firewall).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property var links: []
    Connections { target: pane; Component.onCompleted: Vpn.active = true }
    Component.onCompleted: if (SystemInfo.hasProgram("ip")) SystemInfo.run("ip", ["-brief", "address"], (code, out) => {
        const list = []
        for (const line of out.split("\n")) {
            const f = line.trim().split(/\s+/)
            if (f.length >= 2 && f[0] !== "lo")
                list.push({ name: f[0], state: f[1], wifi: f[0].startsWith("w"), addr: f.slice(2).filter(a => a.indexOf(".") >= 0).map(a => a.split("/")[0]).join(", ") })
        }
        pane.links = list
    })

    Repeater {
        model: pane.links
        Group {
            required property var modelData
            SettingRow {
                header: true
                // macOS names services by kind ("Wi-Fi", "Ethernet"); the kernel name stays visible as the detail
                label: modelData.wifi ? qsTr("Wi-Fi") : modelData.name.startsWith("e") ? qsTr("Ethernet") : modelData.name
                icon: modelData.wifi ? "wifi" : "network"
                iconColor: modelData.state === "UP" ? "blue" : "grey"
                status: modelData.state === "UP" ? qsTr("Connected") : qsTr("Not Connected")
                statusColor: modelData.state === "UP" ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
                Text { text: [modelData.addr, modelData.name].filter(t => t !== "").join("  ·  "); font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
    Group {
        SettingRow {
            // the real firewall state (ufw / firewalld, Privacy backend); click opens Privacy & Security
            header: true
            clickable: true
            onClicked: pane.navigate("privacy")
            label: qsTr("Firewall"); icon: "firewall"; iconColor: "orange"
            status: Privacy.firewall === "on" ? qsTr("Active") : Privacy.firewall === "none" ? qsTr("Not Installed")
                  : Privacy.firewall === "off" ? qsTr("Inactive") : ""
            statusColor: Privacy.firewall === "on" ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
        }
    }
    SectionHeader { text: qsTr("Other Services") }
    Group {
        SettingRow {
            objectName: "vpnLink"
            header: true
            clickable: true
            onClicked: pane.navigate("network/vpn")
            label: qsTr("VPN"); icon: "network"; iconColor: Vpn.summary === qsTr("Connected") ? "blue" : "grey"
            status: Vpn.summary
            statusColor: Vpn.summary === qsTr("Connected") ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
        }
    }
}
