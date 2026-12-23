import QtQuick
import ShelfKit
import ShelfSettings

// Settings > Wi-Fi > Details…: the connected network's addresses and radio facts, Forget This Network…, Disconnect.
AlertSheet {
    id: sheet
    signal forgetRequested(string ssid)
    readonly property var net: Wifi.current
    readonly property var facts: [
        [qsTr("Status"), net.connected ? qsTr("Connected") : qsTr("Connecting\u2026")],
        [qsTr("Security"), net.security || qsTr("None")],
        [qsTr("IP address"), net.ip], [qsTr("Subnet mask"), net.subnet], [qsTr("Router"), net.router],
        [qsTr("DNS servers"), net.dns], [qsTr("Channel"), net.channel], [qsTr("Link speed"), net.speed],
        [qsTr("Wi-Fi address"), net.mac]
    ].filter((f) => !!f[1])
    symbol: "wifi"
    title: net.ssid || ""
    extraText: qsTr("Forget This Network\u2026")
    cancelText: qsTr("Disconnect")
    acceptText: qsTr("Done")
    onAccepted: open = false
    onExtra: { open = false; forgetRequested(net.ssid) }
    onNetChanged: if (net.ssid === undefined) open = false   // disconnected meanwhile
    // Esc = Done; only the button disconnects
    onCanceled: open = false
    onCancelClicked: { open = false; Wifi.disconnectCurrent() }

    Group {
        Repeater {
            model: sheet.facts
            SettingRow {
                required property var modelData
                minHeight: Tokens.settingsWifiFactHeight
                label: modelData[0]
                Text { text: modelData[1]; font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
}
