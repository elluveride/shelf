import QtQuick
import ShelfKit
import ShelfSettings

// Wi-Fi through NetworkManager's D-Bus API (src/wifi.h): on/off, the current network with Details…, saved networks
// (Join, Forget This Network…) and the others in range. Joining a new secured network asks in a sheet.
// Layout: 27-Golden-Gate-Settings-Wi-Fi.png.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property bool usable: Wifi.available && Wifi.enabled
    readonly property bool hasCurrent: usable && Wifi.current.ssid !== undefined
    Component.onCompleted: Wifi.active = true
    Component.onDestruction: Wifi.active = false

    function find(ssid) { return Wifi.known.concat(Wifi.others).find((n) => n.ssid === ssid) || ({ ssid: ssid }) }
    function connect(n) {
        const known = Wifi.known.some((k) => k.ssid === n.ssid)
        if (n.secure && !known) { Wifi.clearError(); joinSheet.ask(n.ssid, n.security, n.enterprise) }
        else Wifi.join(n.ssid)
    }
    function act(what, n) {
        if (what === "join") connect(n)
        else if (what === "disconnect") Wifi.disconnectCurrent()
        else if (what === "details") details.open = true
        else if (what === "forget") { forgetSheet.ssid = n.ssid; forgetSheet.open = true }
    }
    Connections {
        target: Wifi
        function onPasswordNeeded(ssid) {
            if (joinSheet.dismissed === ssid) { joinSheet.dismissed = ""; return }   // cancelled: the row says why
            const n = pane.find(ssid)
            joinSheet.ask(ssid, n.security || "", !!n.enterprise)
        }
        function onJoined(ssid) { if (joinSheet.ssid === ssid) joinSheet.open = false }
    }

    component NetworkRow: SettingRow {
        id: net
        required property int index
        property bool known: false
        // by index, not by item: a refreshed list must not rebuild the row under the pointer or close its menu
        readonly property var modelData: (known ? Wifi.known : Wifi.others)[index] || ({ ssid: "" })
        property var menuNet: ({})
        readonly property bool joining: Wifi.joiningSsid === modelData.ssid
        objectName: "wifiRow:" + modelData.ssid
        minHeight: Tokens.settingsWifiRowHeight
        checkHidden: true
        label: modelData.ssid
        detail: Wifi.errorSsid === modelData.ssid && !joinSheet.open ? Wifi.error
              : modelData.inRange || !pane.usable ? "" : qsTr("Not in range")
        SFSymbol {   // the connected network's check, in the leading column
            parent: net
            visible: !!net.modelData.active
            x: Tokens.settingsCheckX; anchors.verticalCenter: parent.verticalCenter
            name: "checkmark"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelPrimary
        }
        HoverHandler { id: hover; parent: net }
        Text {
            visible: net.joining
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Joining\u2026"); font: Tokens.bodyFont; color: Tokens.labelSecondary
        }
        PushButton {
            objectName: "wifiConnect"
            visible: hover.hovered && !net.joining && !net.modelData.active && !!net.modelData.inRange
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Connect")
            onClicked: pane.connect(net.modelData)
        }
        SFSymbol { anchors.verticalCenter: parent.verticalCenter; visible: !!net.modelData.secure; name: "lock.fill"; pointSize: Tokens.settingsStatusGlyph; color: Tokens.labelPrimary }
        SFSymbol {
            anchors.verticalCenter: parent.verticalCenter
            visible: !!net.modelData.inRange
            name: "wifi"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelPrimary
            opacity: Tokens.settingsSignalFloor + (1 - Tokens.settingsSignalFloor) * (net.modelData.signal || 0) / 100
        }
        ActionMenu {
            objectName: "wifiMenu"
            anchors.verticalCenter: parent.verticalCenter
            actions: {
                const out = []
                if (net.modelData.active) out.push({ value: "details", text: qsTr("Network Details\u2026") }, { value: "disconnect", text: qsTr("Disconnect") })
                else if (net.modelData.inRange) out.push({ value: "join", text: qsTr("Join") })
                if (net.known) out.push({ value: "forget", text: qsTr("Forget This Network\u2026") })
                return out
            }
            onAboutToOpen: net.menuNet = net.modelData
            onActivated: (v) => pane.act(v, net.menuNet)
        }
    }

    Group {
        SettingRow {
            header: true
            label: qsTr("Wi-Fi")
            icon: "wifi"; iconColor: "blue"
            detail: Wifi.available || Wifi.loading
                    ? qsTr("Set up Wi-Fi to wirelessly connect your computer to the internet. Turn on Wi-Fi, then choose a network to join.")
                    : Wifi.serviceRunning ? qsTr("Wi-Fi is unavailable: this computer has no Wi-Fi hardware.")
                                          : qsTr("Wi-Fi is unavailable: the network service (NetworkManager) isn\u2019t running.")
            Switch {
                objectName: "wifiPower"
                large: true
                enabled: Wifi.available
                opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
                checked: Wifi.available && Wifi.enabled
                onToggled: (v) => Wifi.setEnabled(v)
            }
        }
        SettingRow {
            visible: pane.hasCurrent
            label: Wifi.current.ssid || ""
            status: Wifi.current.connected ? qsTr("Connected") : qsTr("Connecting\u2026")
            statusColor: Wifi.current.connected ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; visible: !!Wifi.current.secure; name: "lock.fill"; pointSize: Tokens.settingsStatusGlyph; color: Tokens.labelPrimary }
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "wifi"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelPrimary }
            PushButton { objectName: "wifiDetails"; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Details\u2026"); onClicked: details.open = true }
        }
    }
    Text {   // a problem no row can show (the switch, a network that has gone)
        visible: Wifi.error !== "" && !joinSheet.open && !Wifi.known.concat(Wifi.others).some((n) => n.ssid === Wifi.errorSsid)
        x: Tokens.settingsGroupPadding; width: parent.width - 2 * x
        text: Wifi.error; font: Tokens.subheadlineStyleFont; color: Tokens.portalDialogError; wrapMode: Text.WordWrap
    }

    SectionHeader { visible: knownGroup.visible; text: Wifi.known.length === 1 ? qsTr("Known Network") : qsTr("Known Networks") }
    Group {
        id: knownGroup
        visible: Wifi.available && Wifi.known.length > 0   // forgetting works with Wi-Fi off too
        Repeater { model: Wifi.known.length; NetworkRow { known: true } }
    }
    SectionHeader { visible: pane.usable; text: qsTr("Other Networks") }
    Group {
        visible: pane.usable
        Repeater { model: Wifi.others.length; NetworkRow {} }
        Item {
            property bool topSeparator: false
            visible: Wifi.others.length === 0
            width: parent.width; height: Tokens.settingsItemHeight
            Text {
                anchors.centerIn: parent
                text: Wifi.loading ? qsTr("Looking for networks\u2026") : qsTr("No other networks found")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
    }

    WifiJoinSheet { id: joinSheet; host: pane }
    WifiDetailsSheet { id: details; host: pane; onForgetRequested: (ssid) => pane.act("forget", { ssid: ssid }) }
    AlertSheet {
        id: forgetSheet
        property string ssid
        host: pane
        symbol: "wifi"
        title: qsTr("Forget the Wi-Fi network \u201c%1\u201d?").arg(ssid)
        message: qsTr("Your computer will no longer join this network by itself, and its saved password is deleted.")
        acceptText: qsTr("Forget")
        destructive: true
        onAccepted: { open = false; Wifi.forget(ssid) }
        onCanceled: open = false
        onCancelClicked: open = false
    }
}
