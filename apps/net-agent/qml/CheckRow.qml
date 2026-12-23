import QtQuick
import ShelfKit

// A macOS check box with its label ("Show password", "Remember this password in my keychain").
Item {
    id: c
    property bool checked: false
    property string text
    implicitWidth: box.width + Tokens.netAlertCheckGap + label.implicitWidth
    implicitHeight: Math.max(box.height, label.implicitHeight)
    Rectangle {
        id: box
        anchors.verticalCenter: parent.verticalCenter
        width: Tokens.netAlertCheckSize; height: width
        radius: Tokens.netAlertCheckRadius
        color: c.checked ? Tokens.accent : Tokens.filePanelField
        border.width: c.checked ? 0 : 1
        border.color: Tokens.filePanelFieldStroke
        SFSymbol { anchors.centerIn: parent; visible: c.checked; name: "checkmark"; pointSize: box.width * 0.62; color: "white" }
    }
    Text {
        id: label
        anchors { left: box.right; leftMargin: Tokens.netAlertCheckGap; verticalCenter: parent.verticalCenter }
        text: c.text
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    TapHandler { onTapped: c.checked = !c.checked }
}
