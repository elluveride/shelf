import QtQuick
import ShelfKit
import ShelfPhone

// A firewall is on here, and only root can read what it lets through: said before the first try, because neither side hears of a dropped packet
Group {
    id: note
    visible: Phone.firewallCommand !== ""
    Item {
        width: parent.width; height: col.height + 2 * Tokens.phoneAppCardPadding
        Column {
            id: col
            x: Tokens.phoneAppCardPadding; y: x
            width: parent.width - 2 * x
            spacing: Tokens.phoneAppHeroGap
            Text {
                objectName: "firewallText"
                width: parent.width; wrapMode: Text.Wrap
                text: qsTr("This computer's firewall (%1) is on and may be blocking your phone. If you haven't allowed it yet, run this in Terminal first:").arg(Phone.firewall)
                font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary
                Accessible.role: Accessible.StaticText; Accessible.name: text
            }
            Row {
                width: parent.width; spacing: Tokens.phoneAppGap
                TextEdit {
                    objectName: "firewallCommand"
                    width: parent.width - copy.width - parent.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap
                    text: Phone.firewallCommand
                    textFormat: TextEdit.PlainText
                    font { family: Tokens.fontFamilyMono; pixelSize: Tokens.subheadlineStyleFont.pixelSize }
                    color: Tokens.labelPrimary; selectionColor: Tokens.accent
                    Accessible.role: Accessible.StaticText; Accessible.name: text
                }
                PushButton {
                    id: copy
                    objectName: "firewallCopy"
                    anchors.verticalCenter: parent.verticalCenter
                    text: calm.running ? qsTr("Copied") : qsTr("Copy")
                    Accessible.role: Accessible.Button; Accessible.name: qsTr("Copy the command"); Accessible.onPressAction: clicked()
                    onClicked: { Phone.copy(Phone.firewallCommand); calm.restart() }
                    Timer { id: calm; interval: 2000 }
                }
            }
        }
    }
}
