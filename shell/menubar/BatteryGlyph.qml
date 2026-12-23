import QtQuick
import ShelfKit

// Golden Gate battery (ref 03 @1.55: ~22pt wide incl. cap). With "Show Percentage" on, the number sits inside the
// body (Ars Technica, beta 1); off by default like macOS.
Item {
    id: b
    property int percent: 100
    property bool charging: false
    property color ink: "white"
    property bool showPercent: false
    width: showPercent ? 27 : 23.5; height: showPercent ? 12.5 : 11
    Rectangle {
        id: body
        width: parent.width - 2.5; height: parent.height
        radius: b.showPercent ? 4 : 3.5
        color: Qt.rgba(b.ink.r, b.ink.g, b.ink.b, 0.38)
        Rectangle {
            width: Math.max(radius * 2, (parent.width - 3) * b.percent / 100)
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom; margins: 1.5 }
            radius: 2.5
            color: b.percent <= 20 && !b.charging ? "#ff453a" : b.ink
        }
        Loader {   // a hidden Text would still load its font for every menu bar
            active: b.showPercent
            anchors.centerIn: parent
            sourceComponent: Text {
                text: b.percent
                font.family: Tokens.fontFamily
                font.pixelSize: 10
                font.weight: Font.Bold
                color: Qt.rgba(1 - b.ink.r, 1 - b.ink.g, 1 - b.ink.b, 0.9)
            }
        }
    }
    Rectangle {
        anchors { left: body.right; leftMargin: 1; verticalCenter: body.verticalCenter }
        width: 1.5; height: 4.5; radius: 1
        color: Qt.rgba(b.ink.r, b.ink.g, b.ink.b, 0.5)
    }
}
