import QtQuick
import ShelfKit
import ShelfSetup

// Wi-Fi through NetworkManager (nmcli). Skippable: Continue always works. A wired link is reported as such.
SetupPage {
    id: page
    symbol: "wifi"
    title: qsTr("Wi-Fi Network")
    subtitle: qsTr("Choose a network to connect to the internet. You can skip this and connect later from the menu bar or System Settings.")
    property string selected: ""
    property string password: ""   // page-level: survives a rebuilt network row
    readonly property var selectedNet: {
        for (let i = 0; i < NetworkSetup.networks.length; ++i)
            if (NetworkSetup.networks[i].ssid === selected)
                return NetworkSetup.networks[i]
        return null
    }
    Component.onCompleted: NetworkSetup.refresh()
    Connections {
        target: NetworkSetup
        function onConnectFinished(ok, message) {
            if (ok) {
                page.selected = ""
                page.password = ""
            }
        }
    }

    Column {
        width: parent.width
        spacing: 12

        Rectangle {   // wired link
            objectName: "wiredStatus"
            visible: NetworkSetup.wired
            width: parent.width; height: Tokens.setupAssistantWifiRowHeight
            radius: Tokens.settingsGroupRadius
            color: Tokens.settingsGroup
            Row {
                x: Tokens.settingsGroupPadding; anchors.verticalCenter: parent.verticalCenter; spacing: 10
                SFSymbol { name: "network"; pointSize: 13; color: Tokens.accent; anchors.verticalCenter: parent.verticalCenter }
                Text { text: qsTr("Connected via Ethernet"); font: Tokens.emphasizedFont; color: Tokens.labelPrimary; anchors.verticalCenter: parent.verticalCenter }
            }
            SFSymbol { anchors.right: parent.right; anchors.rightMargin: Tokens.settingsGroupPadding; anchors.verticalCenter: parent.verticalCenter
                       name: "checkmark"; pointSize: 12; color: Tokens.accent }
        }

        Rectangle {   // why there's no list
            objectName: "wifiUnavailable"
            visible: !NetworkSetup.available || (!NetworkSetup.hasWifi && !NetworkSetup.scanning)
            width: parent.width
            height: why.implicitHeight + 2 * Tokens.settingsGroupPadding + 4
            radius: Tokens.settingsGroupRadius
            color: Tokens.settingsGroup
            SFSymbol {
                id: whyIcon
                x: Tokens.settingsGroupPadding + 4; anchors.verticalCenter: parent.verticalCenter
                name: "wifi.slash"; pointSize: 15; color: Tokens.labelSecondary
            }
            Text {
                id: why
                x: whyIcon.x + whyIcon.width + 12
                width: parent.width - x - Tokens.settingsGroupPadding - 4
                anchors.verticalCenter: parent.verticalCenter
                wrapMode: Text.WordWrap
                text: !NetworkSetup.available
                      ? qsTr("NetworkManager isn't running, so Shelf can't list Wi-Fi networks. Continue, and connect later from the menu bar.")
                      : qsTr("This computer has no Wi-Fi hardware.")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
        }

        Item {
            width: parent.width; height: 18
            visible: NetworkSetup.hasWifi
            Text { text: qsTr("Networks"); font: Tokens.headlineStyleFont; color: Tokens.labelPrimary; anchors.verticalCenter: parent.verticalCenter }
            Row {
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                Text { visible: NetworkSetup.scanning; text: qsTr("Searching…"); font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; anchors.verticalCenter: parent.verticalCenter }
                SFSymbol {
                    name: "arrow.clockwise"; pointSize: 12; color: Tokens.labelSecondary
                    anchors.verticalCenter: parent.verticalCenter
                    TapHandler { onTapped: NetworkSetup.refresh() }
                }
            }
        }

        Rectangle {
            visible: NetworkSetup.hasWifi && NetworkSetup.networks.length > 0
            width: parent.width
            height: Math.min(list.height, Tokens.setupAssistantWifiListHeight - (NetworkSetup.wired ? Tokens.setupAssistantWifiRowHeight + 12 : 0))
            radius: Tokens.settingsGroupRadius
            color: Tokens.settingsGroup
            clip: true
            Flickable {
                id: scrolled
                Scroller { of: scrolled }
                anchors.fill: parent
                contentHeight: list.height
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: list
                    width: parent.width
                    Repeater {
                        model: NetworkSetup.networks
                        Column {
                            id: net
                            required property var modelData
                            required property int index
                            readonly property bool open: page.selected === modelData.ssid && modelData.secure && !modelData.active
                            width: list.width
                            Item {
                                objectName: "network-" + net.modelData.ssid
                                width: parent.width; height: Tokens.setupAssistantWifiRowHeight
                                enabled: !net.modelData.enterprise
                                Rectangle { visible: net.index > 0; x: Tokens.settingsGroupPadding; width: parent.width - 2 * x; height: 1; color: Tokens.separator }
                                SFSymbol {
                                    x: Tokens.settingsGroupPadding; anchors.verticalCenter: parent.verticalCenter
                                    name: "wifi"; pointSize: 13; color: Tokens.labelPrimary
                                    opacity: 0.35 + 0.65 * net.modelData.signal / 100
                                }
                                Text {
                                    x: Tokens.settingsGroupPadding + 30; anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - x - 120
                                    elide: Text.ElideRight
                                    text: net.modelData.ssid
                                    font: net.modelData.active ? Tokens.emphasizedFont : Tokens.bodyFont
                                    color: Tokens.labelPrimary
                                    opacity: parent.enabled ? 1 : 0.45
                                }
                                Row {
                                    anchors.right: parent.right; anchors.rightMargin: Tokens.settingsGroupPadding
                                    anchors.verticalCenter: parent.verticalCenter; spacing: 8
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: text !== ""
                                        text: NetworkSetup.joining === net.modelData.ssid ? qsTr("Joining…")
                                            : net.modelData.active ? qsTr("Connected")
                                            : net.modelData.enterprise ? qsTr("Set up later in System Settings") : ""
                                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                                    }
                                    SFSymbol { visible: net.modelData.secure; name: "lock.fill"; pointSize: 10; color: Tokens.labelSecondary; anchors.verticalCenter: parent.verticalCenter }
                                    SFSymbol { visible: net.modelData.active; name: "checkmark"; pointSize: 11; color: Tokens.accent; anchors.verticalCenter: parent.verticalCenter }
                                }
                                TapHandler {
                                    enabled: !NetworkSetup.busy && !net.modelData.active
                                    onTapped: {
                                        if (page.selected !== net.modelData.ssid)
                                            page.password = ""
                                        page.selected = net.modelData.ssid
                                        if (!net.modelData.secure)
                                            NetworkSetup.connectTo(net.modelData.ssid, "")
                                    }
                                }
                            }
                            Item {   // password, inline under the chosen network
                                visible: net.open
                                width: parent.width; height: visible ? Tokens.setupAssistantWifiRowHeight + 8 : 0
                                Rectangle {
                                    x: Tokens.settingsGroupPadding + 30; y: 2
                                    width: parent.width - x - join.width - 2 * Tokens.settingsGroupPadding
                                    height: Tokens.setupAssistantButtonHeight
                                    radius: Tokens.controlRadius
                                    color: Tokens.setupAssistantCard
                                    border.width: 1; border.color: pw.activeFocus ? Tokens.accent : Tokens.separator
                                    TextInput {
                                        id: pw
                                        objectName: "wifiPassword"
                                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                        verticalAlignment: TextInput.AlignVCenter
                                        echoMode: TextInput.Password
                                        font: Tokens.bodyFont; color: Tokens.labelPrimary
                                        clip: true
                                        text: page.password
                                        onTextEdited: page.password = text
                                        onVisibleChanged: if (visible) forceActiveFocus()
                                        onAccepted: NetworkSetup.connectTo(net.modelData.ssid, page.password)
                                        Text {
                                            visible: !pw.text && !pw.activeFocus
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: qsTr("Password"); font: Tokens.bodyFont; color: Tokens.labelTertiary
                                        }
                                    }
                                }
                                SetupButton {
                                    id: join
                                    objectName: "joinButton"
                                    anchors.right: parent.right; anchors.rightMargin: Tokens.settingsGroupPadding; y: 2
                                    primary: true
                                    enabled: page.password.length > 0 && !NetworkSetup.busy
                                    text: qsTr("Join")
                                    onClicked: NetworkSetup.connectTo(net.modelData.ssid, page.password)
                                }
                            }
                        }
                    }
                }
            }
        }

        Text {
            width: parent.width
            visible: NetworkSetup.error !== ""
            wrapMode: Text.WordWrap
            text: NetworkSetup.error
            font: Tokens.subheadlineStyleFont
            color: Tokens.trafficClose
        }
    }
}
