import QtQuick
import ShelfKit
import ShelfShell

// A Control Center module opened up (macOS 26/27): Wi-Fi, Bluetooth, Focus or Sound as one full-width glass panel
// in place of the grid. Header: title + the module's switch; a titled list (networks, devices, Focus modes, outputs);
// "<Module> Settings…" at the bottom opens System Settings on that pane. Lists come from ControlDetails and
// Bluetooth (BlueZ). Clicking a network joins it (a new secured one asks for its password in the row), a device
// connects / disconnects, an output becomes the default. Esc or a click outside goes back to the grid.
Item {
    id: d
    property string kind: ControlDetails.open
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    signal back()
    readonly property bool player: kind === "nowplaying"
    readonly property bool light: kind === "keylight"
    readonly property bool isTile: true
    width: Tokens.controlCenterColumns * (Tokens.controlCenterCell + Tokens.controlCenterGap) - Tokens.controlCenterGap
    height: col.implicitHeight + 2 * Tokens.ccDetailPadding

    readonly property string title: ({ wifi: "Wi-Fi", bluetooth: "Bluetooth", focus: "Focus", sound: "Sound", keylight: "Keyboard" })[kind] || ""
    // no adapter / daemon: no switch, one line saying so (macOS: "Bluetooth Unavailable", "No Wi-Fi Hardware")
    readonly property bool unavailable: kind === "wifi" ? !SystemStatus.wifiAvailable
                                      : kind === "bluetooth" ? !SystemStatus.bluetoothAvailable
                                                               || (!Bluetooth.available && !Bluetooth.loading)
                                      : false
    readonly property bool hasSwitch: (kind === "wifi" || kind === "bluetooth" || kind === "focus") && !unavailable
    // own properties: SystemStatus signals every value on each poll, and `rows` must only change on real changes
    readonly property bool wifiOn: SystemStatus.wifiEnabled
    readonly property bool wifiHere: SystemStatus.wifiAvailable
    readonly property bool btOn: SystemStatus.bluetoothOn && (Bluetooth.powered || !Bluetooth.available)
    signal keyboardReleased()   // a password field closed
    Binding { target: Bluetooth; property: "active"; value: d.kind === "bluetooth" }
    Connections {   // the password alert is an ordinary window: this overlay would cover it
        target: ControlDetails
        function onPasswordAlertExpected() { ShellState.controlCenterOpen = false }
    }
    readonly property bool switchOn: kind === "wifi" ? wifiOn
                                   : kind === "bluetooth" ? btOn
                                   : kind === "focus" ? ShellSettings.activeFocusId !== "" : false
    function toggle() {
        if (kind === "wifi") SystemStatus.setWifiEnabled(!SystemStatus.wifiEnabled)
        else if (kind === "bluetooth") SystemStatus.setBluetoothOn(!btOn)
        else if (kind === "focus") ShellSettings.setActiveFocus(switchOn ? "" : "dnd")
    }
    readonly property string pane: ({ wifi: "wifi", bluetooth: "bluetooth", focus: "focus", sound: "sound", keylight: "keyboard" })[kind] || ""
    function openSettings(p) {
        AppsModel.launch("org.shelf.settings", ["--pane", p || pane])
        ShellState.controlCenterOpen = false
    }

    // rows: [{ section }] headers and [{ text, symbol, tint, trailing, checked, dim, action, busy, ssid }]
    readonly property var rows: {
        const out = []
        if (kind === "wifi") {
            if (!wifiHere) { out.push({ text: qsTr("No Wi-Fi Hardware Installed"), dim: true }); return out }
            if (!wifiOn) { out.push({ text: qsTr("Wi-Fi is turned off"), dim: true }); return out }
            const nets = ControlDetails.wifiNetworks
            const known = nets.filter((n) => n.known || n.active), other = nets.filter((n) => !n.known && !n.active)
            if (known.length) {
                out.push({ section: qsTr("Known Network") })
                for (const n of known) out.push({ text: n.ssid, symbol: "wifi", checked: n.active, trailing: n.secure ? "lock.fill" : "", ssid: n.ssid, action: n.active ? "" : "join" })
            }
            if (other.length) {
                out.push({ section: qsTr("Other Networks") })
                for (const n of other.slice(0, Tokens.ccDetailMaxRows)) out.push({ text: n.ssid, symbol: "wifi", trailing: n.secure ? "lock.fill" : "", dim: n.signal < 35, ssid: n.ssid, action: "join" })
            }
            if (!nets.length) out.push({ section: ControlDetails.loading ? qsTr("Looking for networks\u2026") : qsTr("No networks found") })
        } else if (kind === "bluetooth") {
            if (d.unavailable) { out.push({ text: qsTr("Bluetooth Unavailable"), dim: true }); return out }
            if (!Bluetooth.available) return out   // still asking bluetoothd
            if (!btOn) { out.push({ text: qsTr("Bluetooth is turned off"), dim: true }); return out }
            out.push({ section: qsTr("Devices") })
            for (const b of Bluetooth.devices.slice(0, Tokens.ccDetailMaxRows))
                out.push({ text: b.name, symbol: btSymbol(b.icon), checked: b.connected, busy: b.busy,
                           action: b.busy ? "" : (b.connected ? "btoff:" : "bton:") + b.path })
            if (!Bluetooth.devices.length) out.push({ text: qsTr("No devices"), dim: true })
            if (Bluetooth.errorText !== "") out.push({ error: Bluetooth.errorText })
        } else if (kind === "focus") {
            const on = ShellSettings.activeFocusId
            for (const f of [ShellSettings.focusMode("dnd")].concat(ShellSettings.focusModes))
                out.push({ text: f.name, symbol: f.icon, tint: f.color, checked: f.id === on, action: "focus:" + f.id })
        } else if (kind === "sound") {
            out.push({ section: qsTr("Output") })
            for (const o of ControlDetails.audioOutputs)
                out.push({ text: o.description, symbol: o.kind === "display" ? "display" : o.kind === "headphones" ? "headphones" : "hifispeaker",
                           checked: o.isDefault, action: "sink:" + o.name })
        }
        return out
    }
    function tint(name) {   // a Focus's colour: the pane icon colours, like its icon in System Settings
        return Tokens["settingsIcon" + name.charAt(0).toUpperCase() + name.slice(1)] || Tokens.accent
    }
    function btSymbol(icon) {   // BlueZ's Icon (freedesktop icon names)
        return icon.startsWith("audio-head") ? "headphones" : icon.startsWith("audio") ? "hifispeaker"
             : icon === "input-keyboard" ? "keyboard" : icon === "input-mouse" ? "computermouse"
             : icon === "phone" ? "iphone" : "bluetooth"
    }
    function activate(r) {
        if (!r.action) return
        if (r.action === "join") ControlDetails.chooseWifi(r.ssid)
        else if (r.action.startsWith("bton:")) Bluetooth.connectDevice(r.action.slice(5))
        else if (r.action.startsWith("btoff:")) Bluetooth.disconnectDevice(r.action.slice(6))
        else if (r.action.startsWith("focus:")) ShellSettings.setActiveFocus(r.checked ? "" : r.action.slice(6))
        else if (r.action.startsWith("sink:")) ControlDetails.setDefaultOutput(r.action.slice(5))
    }

    MouseArea { anchors.fill: parent }   // clicks inside never close Control Center

    Column {
        id: col
        x: Tokens.ccDetailPadding; y: Tokens.ccDetailPadding
        width: parent.width - 2 * Tokens.ccDetailPadding

        Loader {   // the player instead of a list
            width: parent.width
            active: d.player
            visible: active
            sourceComponent: NowPlayingDetail { ink: d.ink; ink2: d.ink2 }
        }
        Loader {   // Keyboard Brightness: the slider with its title
            width: parent.width; height: Tokens.controlCenterCell
            active: d.light
            visible: active
            sourceComponent: CCSlider {
                title: qsTr("Keyboard Brightness"); leading: "light.min"; trailing: "light.max"; ink: d.ink
                value: SystemStatus.keyLight; onMoved: (v) => SystemStatus.setKeyLight(v)
            }
        }
        Item {   // header: title + switch
            visible: !d.player && !d.light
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
            model: d.rows.length   // by index: rows keep their items (a typed password) when the list refreshes
            delegate: Column {
              id: entry
              required property int index
              readonly property var modelData: d.rows[index] || ({})
              readonly property bool joining: !!modelData.ssid && ControlDetails.joiningSsid === modelData.ssid
              readonly property string problem: modelData.error || (!form.active && !!modelData.ssid
                                                && ControlDetails.joinErrorSsid === modelData.ssid ? ControlDetails.joinError : "")
              width: col.width
              Item {
                id: row
                readonly property var modelData: entry.modelData
                visible: modelData.error === undefined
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
                    color: !row.modelData.checked ? Tokens.ccOffCircle : row.modelData.tint ? d.tint(row.modelData.tint) : Tokens.accent
                    SFSymbol { anchors.centerIn: parent; name: row.modelData.symbol || ""; pointSize: Tokens.ccDetailRowGlyph; color: "white" }
                }
                Text {
                    visible: row.modelData.section === undefined
                    anchors { left: icon.visible ? icon.right : parent.left; leftMargin: Tokens.ccDetailRowGap
                              right: note.visible ? note.left : trail.left; rightMargin: Tokens.ccDetailRowGap; verticalCenter: parent.verticalCenter }
                    text: row.modelData.text || ""
                    elide: Text.ElideRight
                    font: Tokens.bodyFont
                    color: d.ink
                    opacity: row.modelData.dim ? 0.6 : 1
                }
                Text {
                    id: note
                    visible: entry.joining || !!row.modelData.busy
                    anchors { right: trail.visible ? trail.left : parent.right; rightMargin: Tokens.ccDetailRowGap; verticalCenter: parent.verticalCenter }
                    text: entry.joining ? qsTr("Joining\u2026") : row.modelData.checked ? qsTr("Disconnecting\u2026") : qsTr("Connecting\u2026")
                    font: Tokens.footnoteStyleEmphasizedFont; color: d.ink2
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
              Loader {
                id: form
                width: col.width
                active: !!entry.modelData.ssid && ControlDetails.passwordSsid === entry.modelData.ssid
                visible: active
                sourceComponent: WifiPasswordForm {
                    ssid: entry.modelData.ssid || ""
                    ink: d.ink; ink2: d.ink2
                    onClosed: d.keyboardReleased()
                }
              }
              Text {
                visible: entry.problem !== ""
                x: Tokens.ccDetailRowIcon + Tokens.ccDetailRowGap; width: col.width - x
                bottomPadding: Tokens.ccDetailJoinBottom
                text: entry.problem
                font: Tokens.footnoteStyleEmphasizedFont
                color: Tokens.portalDialogError
                wrapMode: Text.Wrap
              }
            }
        }

        Rectangle { width: parent.width; height: Tokens.ccDetailSeparator; color: Tokens.ccRim; visible: !d.player }
        Item {   // "<Module> Settings…"
            width: parent.width
            height: Tokens.ccDetailFooterHeight
            visible: !d.player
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
