import QtQuick
import ShelfKit

// An app icon with its name under it (Apps view).
Item {
    id: c
    property var app
    property real size: 64
    signal activated()
    width: Math.max(size + 30, 100)
    height: size + 34
    AppIcon { id: icon; anchors.horizontalCenter: parent.horizontalCenter; name: c.app.icon; size: c.size; opacity: ma.pressed ? 0.7 : 1 }
    Text {
        anchors { top: icon.bottom; topMargin: 6; horizontalCenter: parent.horizontalCenter }
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        text: c.app.name
        font: Tokens.subheadlineStyleFont
        color: "white"
        style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.25)
    }
    MouseArea { id: ma; anchors.fill: parent; onClicked: c.activated() }
}
