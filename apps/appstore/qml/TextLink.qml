import QtQuick
import ShelfKit

// A word that does something, in the accent colour.
Text {
    id: link
    signal clicked()
    textFormat: Text.PlainText
    font: Tokens.bodyStyleFont
    color: Tokens.accent
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: clicked()
    MouseArea {
        anchors.fill: parent
        anchors.margins: -Tokens.appStoreHitSlop
        cursorShape: Qt.PointingHandCursor
        onClicked: link.clicked()
    }
}
