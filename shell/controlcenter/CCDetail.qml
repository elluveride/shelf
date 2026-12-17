import QtQuick
import ShelfKit
import ShelfShell

// A Control Center module opened up (macOS 26/27): Wi-Fi, Bluetooth, Focus or Sound as one full-width glass panel
// in place of the grid. Header: title + the module's switch; a titled list (networks, devices, Focus modes, outputs);
// "<Module> Settings…" at the bottom opens System Settings on that pane. Lists come from ControlDetails (read-only,
// except choosing the sound output). Esc or a click outside goes back to the grid.
Item {
    id: d
    property string kind: ControlDetails.open
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    signal back()
    readonly property bool isTile: true
    width: Tokens.controlCenterColumns * (Tokens.controlCenterCell + Tokens.controlCenterGap) - Tokens.controlCenterGap
    height: col.implicitHeight + 2 * Tokens.ccDetailPadding

    readonly property string title: ({ wifi: "Wi-Fi", bluetooth: "Bluetooth", focus: "Focus", sound: "Sound" })[kind] || ""
    // no adapter / daemon: no switch, one line saying so (macOS: "Bluetooth Unavailable", "No Wi-Fi Hardware")
    readonly property bool unavailable: kind === "wifi" ? !SystemStatus.wifiAvailable
                                      : kind === "bluetooth" ? !SystemStatus.bluetoothAvailable
                                                               || (!ControlDetails.bluetoothAvailable && !ControlDetails.loading)
                                      : false
    readonly property bool hasSwitch: (kind === "wifi" || kind === "bluetooth" || kind === "focus") && !unavailable
    readonly property bool switchOn: kind === "wifi" ? SystemStatus.wifiEnabled
                                   : kind === "bluetooth" ? SystemStatus.bluetoothOn
                                   : kind === "focus" ? ShellSettings.doNotDisturbActive : false
    function toggle() {
        if (kind === "wifi") SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled)
        else if (kind === "bluetooth") SystemStatus.setBluetoothOn(!SystemStatus.bluetoothOn)
        else if (kind === "focus") ShellSettings.doNotDisturb = !ShellSettings.doNotDisturb
    }
    readonly property string pane: ({ wifi: "wifi", bluetooth: "bluetooth", focus: "focus", sound: "sound" })[kind] || ""
    function openSettings(p) {
        AppsModel.launch("org.shelf.settings", ["--pane", p || pane])
        ShellState.controlCenterOpen = false
    }

    // rows: [{ section }] headers and [{ text, symbol, trailing, checked, dim, action }]
    readonly property var rows: {
        const out = []
        if (kind === "wifi") {
            if (!SystemStatus.wifiAvailable) { out.push({ text: qsTr("No Wi-Fi Hardware Installed"), dim: true }); return out }
            if (!SystemStatus.wifiEnabled) { out.push({ text: qsTr("Wi-Fi is turned off"), dim: true }); return out }
            const nets = ControlDetails.wifiNetworks
            const known = nets.filter((n) => n.known || n.active), other = nets.filter((n) => !n.known && !n.active)
            if (known.length) {
                out.push({ section: qsTr("Known Network") })
                for (const n of known) out.push({ text: n.ssid, symbol: "wifi", checked: n.active, trailing: n.secure ? "lock.fill" : "", dim: false })
            }
            if (other.length) {
                out.push({ section: qsTr("Other Networks") })
                for (const n of other.slice(0, Tokens.ccDetailMaxRows)) out.push({ text: n.ssid, symbol: "wifi", trailing: n.secure ? "lock.fill" : "", dim: n.signal < 35 })
            }
            if (!nets.length) out.push({ section: ControlDetails.loading ? qsTr("Looking for networks\u2026") : qsTr("No networks found") })
        } else if (kind === "bluetooth") {
            if (d.unavailable) { out.push({ text: qsTr("Bluetooth Unavailable"), dim: true }); return out }
            if (!ControlDetails.bluetoothAvailable) return out   // still asking bluetoothctl
            if (!SystemStatus.bluetoothOn) { out.push({ text: qsTr("Bluetooth is turned off"), dim: true }); return out }
            out.push({ section: qsTr("Devices") })
            for (const b of ControlDetails.bluetoothDevices.slice(0, Tokens.ccDetailMaxRows))
                out.push({ text: b.name, symbol: "bluetooth", checked: b.connected, trailing: "" })
            if (!ControlDetails.bluetoothDevices.length) out.push({ text: qsTr("No devices"), dim: true })
        } else if (kind === "focus") {
            out.push({ text: qsTr("Do Not Disturb"), symbol: "moon.fill", checked: ShellSettings.doNotDisturbActive, action: "dnd" })
        } else if (kind === "sound") {
            out.push({ section: qsTr("Output") })
            for (const o of ControlDetails.audioOutputs)
                out.push({ text: o.description, symbol: o.kind === "display" ? "display" : o.kind === "headphones" ? "headphones" : "hifispeaker",
                           checked: o.isDefault, action: "sink:" + o.name })
        }
        return out
    }
    function activate(r) {
        if (!r.action) return
        if (r.action === "dnd") ShellSettings.doNotDisturb = !ShellSettings.doNotDisturb
        else if (r.action.startsWith("sink:")) ControlDetails.setDefaultOutput(r.action.slice(5))
    }

    MouseArea { anchors.fill: parent }   // clicks inside never close Control Center

    Column {
        id: col
        x: Tokens.ccDetailPadding; y: Tokens.ccDetailPadding
        width: parent.width - 2 * Tokens.ccDetailPadding

        Item {   // header: title + switch
            width: parent.width
            height: Tokens.ccDetailHeaderHeight
            Text {
                anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
                text: d.title; font: Tokens.headlineStyleFont; color: d.ink
            }
            Rectangle {
                id: sw
                objectName: "ccDetailSwitch"
                visible: d.hasSwitch
                anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                width: Tokens.ccDetailSwitchWidth; height: Tokens.ccDetailSwitchHeight; radius: height / 2
                color: d.switchOn ? Tokens.accent : Tokens.ccOffCircle
                Rectangle {
                    width: parent.height - 4; height: width; radius: width / 2
                    x: d.switchOn ? parent.width - width - 2 : 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: "white"
                }
                MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: d.toggle() }
            }
        }
        Rectangle { width: parent.width; height: Tokens.ccDetailSeparator; color: Tokens.ccRim; visible: d.rows.length > 0 }

        Repeater {
            model: d.rows
            delegate: Item {
                id: row
                required property var modelData
                width: col.width
                height: modelData.section !== undefined ? (modelData.section ? Tokens.ccDetailSectionHeight + Tokens.ccDetailSectionTop : 0)
                                                        : Tokens.ccDetailRowHeight
                Text {
                    visible: row.modelData.section !== undefined
                    anchors { left: parent.left; leftMargin: 4; bottom: parent.bottom; bottomMargin: 4 }
                    text: row.modelData.section || ""
                    font: Tokens.footnoteStyleEmphasizedFont
                    color: d.ink2
                }
                Rectangle {
                    visible: row.modelData.section === undefined && hover.hovered && !!row.modelData.action
                    anchors.fill: parent
                    radius: Tokens.ccDetailRowRadius
                    color: Tokens.ccTrackEmpty
                }
                Rectangle {   // device/network glyph in a circle; accent when connected / chosen
                    id: icon
                    visible: row.modelData.section === undefined && !!row.modelData.symbol
                    anchors { left: parent.left; leftMargin: 2; verticalCenter: parent.verticalCenter }
                    width: Tokens.ccDetailRowIcon; height: width; radius: width / 2
                    color: row.modelData.checked ? Tokens.accent : Tokens.ccOffCircle
                    SFSymbol { anchors.centerIn: parent; name: row.modelData.symbol || ""; pointSize: Tokens.ccDetailRowGlyph; color: "white" }
                }
                Text {
                    visible: row.modelData.section === undefined
                    anchors { left: icon.visible ? icon.right : parent.left; leftMargin: Tokens.ccDetailRowGap
                              right: trail.left; rightMargin: Tokens.ccDetailRowGap; verticalCenter: parent.verticalCenter }
                    text: row.modelData.text || ""
                    elide: Text.ElideRight
                    font: Tokens.bodyFont
                    color: d.ink
                    opacity: row.modelData.dim ? 0.6 : 1
                }
                SFSymbol {
                    id: trail
                    visible: row.modelData.section === undefined && !!row.modelData.trailing
                    anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                    name: row.modelData.trailing || "lock.fill"; pointSize: Tokens.ccDetailRowGlyph; color: d.ink2
                }
                HoverHandler { id: hover }
                TapHandler { enabled: row.modelData.section === undefined; onTapped: d.activate(row.modelData) }
            }
        }

        Rectangle { width: parent.width; height: Tokens.ccDetailSeparator; color: Tokens.ccRim }
        Item {   // "<Module> Settings…"
            width: parent.width
            height: Tokens.ccDetailFooterHeight
            Rectangle { anchors.fill: parent; radius: Tokens.ccDetailRowRadius; color: Tokens.ccTrackEmpty; visible: footHover.hovered }
            Text {
                anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
                text: qsTr("%1 Settings\u2026").arg(d.title)
                font: Tokens.bodyFont; color: d.ink
            }
            HoverHandler { id: footHover }
            TapHandler { onTapped: d.openSettings() }
        }
    }
}
