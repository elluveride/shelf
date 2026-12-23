import QtQuick
import ShelfKit
import ShelfSettings

// Bluetooth through BlueZ over D-Bus (shell/backend/bluetooth.h): power, My Devices (Connect / Disconnect, the info
// button opens Forget This Device) and Nearby Devices, searched for only while this pane is open, like macOS.
// Pairing codes are asked by shelf-net-agent's alerts. bluetoothd stopped / no adapter: unavailable, with the reason.
// Layout: 27-Golden-Gate-Settings-Bluetooth.png.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property string infoPath: ""      // the device whose info row is open
    property bool confirming: false   // ... and asked to be forgotten
    readonly property bool usable: Bluetooth.available && Bluetooth.powered
    onUsableChanged: Bluetooth.setDiscovering(usable)
    Component.onCompleted: Bluetooth.active = true
    Component.onDestruction: Bluetooth.active = false   // stops the search too

    function symbolFor(icon) {   // BlueZ's Icon (freedesktop icon names)
        return icon.startsWith("audio-head") ? "headphones" : icon.startsWith("audio") ? "hifispeaker"
             : icon === "input-keyboard" ? "keyboard" : icon === "input-mouse" ? "computermouse"
             : icon === "phone" ? "iphone" : "bluetooth"
    }

    Group {
        SettingRow {
            header: true
            label: qsTr("Bluetooth")
            icon: "bluetooth"; iconColor: "blue"
            detail: Bluetooth.available || Bluetooth.loading
                    ? qsTr("Connect to accessories you can use for activities such as streaming music, typing, and gaming.")
                    : Bluetooth.serviceRunning ? qsTr("Bluetooth is unavailable: this computer has no Bluetooth adapter, or it\u2019s switched off.")
                                               : qsTr("Bluetooth is unavailable: the Bluetooth service (bluetooth.service) isn\u2019t running.")
            Switch {
                objectName: "bluetoothPower"
                large: true
                enabled: Bluetooth.available   // the row stays readable: it says why
                opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
                checked: Bluetooth.powered
                onToggled: (v) => Bluetooth.setPowered(v)
            }
        }
    }
    Text {
        visible: Bluetooth.errorText !== ""
        x: Tokens.settingsGroupPadding; width: parent.width - 2 * x
        text: Bluetooth.errorText
        font: Tokens.subheadlineStyleFont
        color: Tokens.portalDialogError
        wrapMode: Text.WordWrap
    }

    SectionHeader { visible: myDevices.visible; text: qsTr("My Devices") }
    Group {
        id: myDevices
        visible: pane.usable && Bluetooth.devices.length > 0
        Repeater {
            model: Bluetooth.devices
            SettingRow {
                required property var modelData
                label: modelData.name
                icon: pane.symbolFor(modelData.icon); iconColor: "grey"
                status: modelData.busy ? (modelData.connected ? qsTr("Disconnecting\u2026") : qsTr("Connecting\u2026"))
                                       : modelData.connected ? qsTr("Connected") : qsTr("Not Connected")
                statusColor: modelData.connected ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
                PushButton {
                    anchors.verticalCenter: parent.verticalCenter
                    enabled: !modelData.busy
                    text: modelData.connected ? qsTr("Disconnect") : qsTr("Connect")
                    onClicked: modelData.connected ? Bluetooth.disconnectDevice(modelData.path) : Bluetooth.connectDevice(modelData.path)
                }
                SFSymbol {
                    objectName: "bluetoothInfo"
                    anchors.verticalCenter: parent.verticalCenter
                    name: "info.circle"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelSecondary
                    TapHandler {
                        onTapped: {
                            pane.confirming = false
                            pane.infoPath = pane.infoPath === modelData.path ? "" : modelData.path
                        }
                    }
                }
            }
        }
    }
    Group {   // the info button's details: address and Forget This Device, which asks once more
        id: info
        readonly property var device: Bluetooth.devices.find((d) => d.path === pane.infoPath) || null
        visible: myDevices.visible && device !== null
        SettingRow {
            label: info.device ? info.device.name : ""
            detail: pane.confirming ? qsTr("Forget this device? You\u2019ll have to pair it again to use it.")
                                    : info.device ? info.device.address : ""
            PushButton {
                visible: !pane.confirming
                text: qsTr("Forget This Device\u2026")
                onClicked: pane.confirming = true
            }
            PushButton { visible: pane.confirming; text: qsTr("Cancel"); onClicked: pane.confirming = false }
            PushButton {
                visible: pane.confirming
                text: qsTr("Forget Device")
                onClicked: {
                    const path = pane.infoPath
                    pane.confirming = false
                    pane.infoPath = ""
                    Bluetooth.forgetDevice(path)
                }
            }
        }
    }

    SectionHeader { visible: pane.usable; text: qsTr("Nearby Devices") }
    Group {
        visible: pane.usable
        Repeater {
            model: Bluetooth.nearby
            SettingRow {
                required property var modelData
                label: modelData.name
                icon: pane.symbolFor(modelData.icon); iconColor: "grey"
                PushButton {
                    enabled: !modelData.busy
                    text: modelData.busy ? qsTr("Connecting\u2026") : qsTr("Connect")
                    onClicked: Bluetooth.pairDevice(modelData.path)
                }
            }
        }
        Item {
            property bool topSeparator: false
            visible: Bluetooth.nearby.length === 0
            width: parent.width; height: Tokens.settingsItemHeight
            Text {
                anchors.centerIn: parent
                text: qsTr("Searching\u2026"); font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
    }
}
