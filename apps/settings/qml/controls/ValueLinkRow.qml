import QtQuick
import ShelfKit

// LinkRow with a value before the chevron ("Location Services  0 >", "Do Not Disturb  On >").
SettingRow {
    id: link
    property string target
    property string value
    signal open(string target)
    minHeight: Tokens.settingsLinkRowHeight
    clickable: true
    onClicked: link.open(link.target)
    Text {
        anchors.verticalCenter: parent.verticalCenter
        visible: link.value !== ""
        text: link.value; font: Tokens.bodyFont; color: Tokens.labelSecondary
    }
    SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.right"; pointSize: 9; color: Tokens.labelTertiary }
}
