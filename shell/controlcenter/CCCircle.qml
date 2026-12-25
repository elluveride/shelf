import QtQuick
import ShelfKit

// 1x1 circle button: white glyph on the clear glass; ON = white disc with a black glyph.
Item {
    id: m
    anchors.fill: parent
    property string symbol
    property string accessibleName
    property bool on: false
    property color ink: Tokens.ccLabel
    signal toggled()
    Rectangle { anchors.fill: parent; radius: width / 2; color: "white"; visible: m.on }
    SFSymbol { anchors.centerIn: parent; name: m.symbol; pointSize: Tokens.controlCenterCircleGlyph; color: m.on ? "black" : m.ink }
    MouseArea { anchors.fill: parent; onClicked: m.toggled() }
}
