import QtQuick
import ShelfKit

Item {
    id: s
    required property var host
    property bool active: false
    property color fill: s.host.highlight   // the HUD's source item uses Tokens.hudMenuPill
    signal clicked()
    property string label: ""        // what a screen reader says
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: s.clicked()
    property string itemId: ""       // its place in the bar's right side (BarOrder.js); "" = placed by hand
    property bool wanted: true       // there is something to show
    property bool folded: false      // no room: behind the chevron (Overflow.js, set by the bar)
    visible: wanted && !folded
    onWantedChanged: if (itemId) host.arrange()
    onWidthChanged: if (itemId) host.arrange()
    Behavior on x { enabled: s.itemId !== "" && s.host.arranging && s.host.dragItem !== s; MotionAnimation { role: "reorder"; curve: "easeOut" } }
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
