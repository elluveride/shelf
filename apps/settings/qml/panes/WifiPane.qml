import QtQuick
import ShelfKit
import ShelfSettings

// Wi-Fi through NetworkManager (nmcli): the radio switch is real; networks are listed read-only.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property bool hasNm: SystemInfo.hasProgram("nmcli")
    property bool on: false
    property var networks: []
    function refresh() {
        if (!hasNm) return
        SystemInfo.run("nmcli", ["radio", "wifi"], (code, out) => pane.on = code === 0 && out.trim() === "enabled")
        SystemInfo.run("nmcli", ["-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "dev", "wifi", "list"], (code, out) => {
            const list = []
            for (const line of out.split("\n")) {
                const f = line.split(":")
                if (f.length >= 4 && f[1] !== "")
                    list.push({ active: f[0] === "*", ssid: f[1], signal: parseInt(f[2]), secure: f[3] !== "" && f[3] !== "--" })
            }
            pane.networks = list
        })
    }
    Component.onCompleted: refresh()

    Group {
        SettingRow {
            header: true
            label: qsTr("Wi-Fi")
            icon: "wifi"; iconColor: "blue"
            enabled: pane.hasNm
            detail: pane.hasNm ? qsTr("Set up Wi-Fi to wirelessly connect your computer to the internet. Turn on Wi-Fi, then choose a network to join.")
                               : qsTr("NetworkManager (nmcli) isn't installed, so Shelf can't control Wi-Fi.")
            Switch {
                large: true
                checked: pane.on
                onToggled: (v) => SystemInfo.run("nmcli", ["radio", "wifi", v ? "on" : "off"], () => pane.refresh())
            }
        }
    }
    SectionHeader { visible: pane.networks.length > 0; text: qsTr("Networks") }
    Group {
        visible: pane.networks.length > 0
        Repeater {
            model: pane.networks
            SettingRow {
                required property var modelData
                label: modelData.ssid
                detail: modelData.active ? qsTr("Connected") : ""
                SFSymbol { visible: modelData.secure; name: "lock.fill"; pointSize: 10; color: Tokens.labelSecondary }
                SFSymbol { name: "wifi"; pointSize: 12; color: Tokens.labelPrimary; opacity: 0.4 + 0.6 * modelData.signal / 100 }
            }
        }
    }
}
