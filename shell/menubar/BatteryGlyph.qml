import QtQuick
import ShelfKit

// Golden Gate battery: the percentage sits inside the battery body (Ars Technica, beta 1).
Item {
    id: b
    property int percent: 100
    property bool charging: false
    property color ink: "white"
    width: 27; height: 12.5
    Rectangle {
        id: body
        width: 24.5; height: parent.height
        radius: 4
        color: Qt.rgba(b.ink.r, b.ink.g, b.ink.b, 0.38)
        Rectangle {
            width: Math.max(radius * 2, (parent.width - 3) * b.percent / 100)
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom; margins: 1.5 }
            radius: 2.5
            color: b.percent <= 20 && !b.charging ? "#ff453a" : b.ink
        }
        Text {
            anchors.centerIn: parent
            text: b.percent
            font.family: Tokens.fontFamily
            font.pixelSize: 10
            font.weight: Font.Bold
            color: Qt.rgba(1 - b.ink.r, 1 - b.ink.g, 1 - b.ink.b, 0.9)
        }
    }
    Rectangle {
        anchors { left: body.right; leftMargin: 1; verticalCenter: body.verticalCenter }
        width: 1.5; height: 4.5; radius: 1
        color: Qt.rgba(b.ink.r, b.ink.g, b.ink.b, 0.5)
    }
}
