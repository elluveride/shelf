import QtQuick
import ShelfKit

Item {
    id: s
    required property var host
    property bool active: false
    property color fill: s.host.highlight   // the HUD's source item uses Tokens.hudMenuPill
    signal clicked()
    implicitWidth: 28
    height: parent ? parent.height : Tokens.menuBarHeight
    Rectangle {
        anchors.centerIn: parent
        width: parent.width; height: parent.height - 4
        radius: height / 2
        color: s.fill
        visible: s.active || ma.pressed
    }
    MouseArea { id: ma; anchors.fill: parent; onClicked: s.clicked() }
}
