import QtQuick
import ShelfKit
import ShelfSettings

// Privacy & Security (Golden Gate): intro card; Location Services and the per-resource permission lists from
// xdg-desktop-portal's permission store (rows open working sub-panes); Security rows read the real state of disk
// encryption (LUKS) and the firewall (ufw/firewalld).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Privacy.refresh()

    function countText(n) { return n === 0 ? qsTr("None") : n === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(n) }
    readonly property var cats: Privacy.categories

    HeroCard {
        symbol: "hand.raised.fill"; tint: "blue"; title: qsTr("Privacy")
        text: qsTr("Control which sandboxed apps can use your location, camera, microphone and screen. Apps from Flatpak ask through desktop portals; your answers are listed here.")
    }
    Group {
        Repeater {
            model: pane.cats.slice(0, 1)
            LinkRow {
                id: locRow
                required property var modelData
                label: modelData.title; icon: modelData.symbol; iconColor: modelData.tint
                target: "privacy/" + modelData.id
                onOpen: (t) => pane.navigate(t)
                Text { text: String(locRow.modelData.count); font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
    Group {
        Repeater {
            model: pane.cats.slice(1)
            LinkRow {
                required property var modelData
                label: modelData.title; icon: modelData.symbol; iconColor: modelData.tint
                detail: pane.countText(modelData.count)
                target: "privacy/" + modelData.id
                onOpen: (t) => pane.navigate(t)
            }
        }
    }
    Text {
        visible: !Privacy.storeAvailable
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("xdg-desktop-portal's permission store isn't running, so no app permissions can be shown.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }

    SectionHeader { text: qsTr("Security") }
    Group {
        SettingRow {
            label: qsTr("Disk encryption")
            icon: "lock.fill"; iconColor: "grey"
            detail: Privacy.encryption === "on" ? qsTr("Your startup disk is encrypted with LUKS. It's unlocked with your passphrase at boot.")
                  : Privacy.encryption === "off" ? qsTr("Your startup disk isn't encrypted. Encrypting it means reinstalling with LUKS.")
                  : qsTr("Couldn't read the disk layout (lsblk).")
            Text {
                text: Privacy.encryption === "on" ? qsTr("On") : Privacy.encryption === "off" ? qsTr("Off") : qsTr("Unknown")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
        SettingRow {
            label: qsTr("Firewall")
            icon: "shield.lefthalf.filled"; iconColor: "grey"
            detail: Privacy.firewall === "none" ? qsTr("No firewall (ufw or firewalld) is installed.")
                  : qsTr("Managed by %1. Changing it needs administrator rights (sudo %2).")
                    .arg(Privacy.firewallTool).arg(Privacy.firewallTool === "ufw" ? "ufw enable|disable" : "firewall-cmd")
            Text {
                text: Privacy.firewall === "on" ? qsTr("Active") : Privacy.firewall === "off" ? qsTr("Inactive")
                    : Privacy.firewall === "none" ? qsTr("Not installed") : qsTr("Unknown")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
    }
}
