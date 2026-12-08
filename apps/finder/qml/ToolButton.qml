import QtQuick
import ShelfKit

// A symbol button inside a ToolCapsule.
Item {
    id: b
    property string symbol
    signal clicked()
    height: parent ? parent.height : Tokens.finderControlHeight
    opacity: enabled ? 1 : 0.35
    SFSymbol {
        anchors.centerIn: parent
        name: b.symbol
        pointSize: Tokens.finderToolbarSymbol
        color: Tokens.finderGlyph
    }
    Rectangle {
        anchors.centerIn: parent
        width: Tokens.finderViewPillWidth; height: Tokens.finderViewPillHeight; radius: height / 2
        color: Tokens.finderViewPill
        opacity: tap.pressed ? 1 : 0
        z: -1
    }
    TapHandler { id: tap; onTapped: b.clicked() }
}
