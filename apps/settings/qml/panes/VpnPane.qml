import QtQuick
import QtQuick.Dialogs
import ShelfKit
import ShelfSettings

// Network > VPN: NetworkManager's VPN and WireGuard connections with a switch each. Passwords are asked for by shelf-net-agent.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    property string removing: ""
    property string removingName: ""
    Component.onCompleted: { Vpn.clearProblem(); Vpn.active = true }

    SectionHeader { first: true; text: qsTr("VPN"); detail: qsTr("A VPN sends this computer\u2019s network traffic through another network. Whoever runs it can see where it goes.") }
    Group {
        SettingRow {
            visible: Vpn.connections.length === 0
            enabled: false
            label: Vpn.serviceRunning ? qsTr("No VPN Connections") : qsTr("NetworkManager isn\u2019t running")
        }
        Repeater {
            model: Vpn.connections
            SettingRow {
                id: row
                required property var modelData
                objectName: "vpnRow"
                detail: what
                icon: "network"; iconColor: modelData.state === "on" ? "blue" : "grey"
                label: modelData.name
                readonly property string what: modelData.error !== "" ? modelData.error
                      : modelData.kind + " \u00b7 " + (modelData.state === "on" ? qsTr("Connected") : modelData.state === "connecting" ? qsTr("Connecting\u2026") : qsTr("Not Connected"))
                PushButton {
                    objectName: "vpnRemove"
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Remove\u2026")
                    Accessible.name: qsTr("Remove %1").arg(row.modelData.name)
                    onClicked: { pane.removing = row.modelData.path; pane.removingName = row.modelData.name; ask.open = true }
                }
                Switch {
                    objectName: "vpnSwitch"
                    anchors.verticalCenter: parent.verticalCenter
                    Accessible.name: row.modelData.name + ", " + row.what
                    checked: row.modelData.state !== "off"
                    onToggled: (v) => v ? Vpn.connectTo(row.modelData.path) : Vpn.disconnectFrom(row.modelData.path)
                }
            }
        }
    }
    FooterButtons {
        PushButton { objectName: "vpnImport"; text: Vpn.busy ? qsTr("Importing\u2026") : qsTr("Import Configuration\u2026"); enabled: Vpn.serviceRunning && !Vpn.busy; onClicked: { Vpn.clearProblem(); chooser.open() } }
    }
    Text {
        objectName: "vpnProblem"
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        visible: text !== ""
        text: Vpn.problem
        font: Tokens.bodyFont; color: Tokens.labelPrimary; wrapMode: Text.WordWrap
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: Vpn.openVpn ? qsTr("WireGuard (.conf) and OpenVPN (.ovpn) files can be imported.")
                          : qsTr("WireGuard files (.conf) can be imported. OpenVPN files need the package networkmanager-openvpn.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }
    FileDialog {
        id: chooser
        title: qsTr("Import a VPN configuration")
        nameFilters: [qsTr("VPN configurations (*.conf *.ovpn)")]
        onAccepted: Vpn.importFile(selectedFile)
    }
    PaneSheet {
        id: ask
        alert: true
        title: qsTr("Remove \u201c%1\u201d?").arg(pane.removingName)
        message: qsTr("Its keys and settings are deleted from this computer. The file it was imported from stays.")
        acceptText: qsTr("Remove")
        destructive: true
        onAccepted: { open = false; Vpn.remove(pane.removing) }
    }
}
