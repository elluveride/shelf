import QtQuick
import ShelfKit

Item {
    id: m
    anchors.fill: parent
    property string symbol
    property bool on: false
    property color ink
    signal toggled()
    Rectangle { anchors.fill: parent; radius: width / 2; color: "white"; visible: m.on }
    SFSymbol { anchors.centerIn: parent; name: m.symbol; pointSize: 19; color: m.on ? "black" : m.ink }
    MouseArea { anchors.fill: parent; onClicked: m.toggled() }
}
