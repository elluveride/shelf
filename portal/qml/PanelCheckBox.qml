import QtQuick
import ShelfKit

// macOS check box (a boolean portal choice): 14 pt rounded square, accent-filled with a white check when on.
Item {
    id: cb
    property string text
    property bool checked: false
    signal toggled(bool checked)
    implicitWidth: box.width + 6 + label.implicitWidth
    implicitHeight: Tokens.filePanelControlHeight
    width: implicitWidth; height: implicitHeight
    Rectangle {
        id: box
        anchors.verticalCenter: parent.verticalCenter
        width: 14; height: 14; radius: 4
        color: cb.checked ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.filePanelField
        border.width: cb.checked ? 0 : 1
        border.color: Tokens.filePanelFieldStroke
        SFSymbol {
            visible: cb.checked
            anchors.centerIn: parent
            name: "checkmark"; pointSize: 9
            color: "white"
        }
    }
    Text {
        id: label
        x: box.width + 6
        anchors.verticalCenter: parent.verticalCenter
        text: cb.text
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    TapHandler { onTapped: cb.toggled(!cb.checked) }
}
