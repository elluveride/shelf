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
    readonly property var current: networks.find(n => n.active) || null
    readonly property var others: networks.filter(n => !n.active)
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
            // one row per SSID (several access points share a name), strongest first, like macOS
            const best = {}
            for (const n of list)
                if (!best[n.ssid] || n.active || (!best[n.ssid].active && n.signal > best[n.ssid].signal))
                    best[n.ssid] = n
            pane.networks = Object.values(best).sort((a, b) => b.signal - a.signal)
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
        SettingRow {
            visible: !!pane.current
            label: pane.current ? pane.current.ssid : ""
            status: qsTr("Connected"); statusColor: Tokens.settingsStatusOn
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; visible: !!pane.current && pane.current.secure; name: "lock.fill"; pointSize: Tokens.settingsStatusGlyph; color: Tokens.labelPrimary }
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "wifi"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelPrimary }
            Tip {
                anchors.verticalCenter: parent.verticalCenter
                reason: qsTr("Connection details (IP, DNS, proxies) aren't wired up yet; Network shows the addresses.")
                PushButton { text: qsTr("Details…") }
            }
        }
    }
    SectionHeader { visible: pane.others.length > 0; text: qsTr("Other Networks") }
    Group {
        visible: pane.others.length > 0
        Repeater {
            model: pane.others
            SettingRow {
                required property var modelData
                label: modelData.ssid
                SFSymbol { visible: modelData.secure; name: "lock.fill"; pointSize: Tokens.settingsStatusGlyph; color: Tokens.labelPrimary }
                SFSymbol { name: "wifi"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelPrimary; opacity: Tokens.settingsSignalFloor + (1 - Tokens.settingsSignalFloor) * modelData.signal / 100 }
            }
        }
    }
}
