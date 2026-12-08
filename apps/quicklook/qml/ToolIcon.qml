import QtQuick
import ShelfKit

// A borderless toolbar glyph in the Quick Look title bar (Markup, Rotate, Share): toolPitch wide.
Item {
    id: tool
    property string symbol
    property string tip
    signal clicked()
    width: Tokens.quicklookToolPitch
    height: Tokens.quicklookButtonHeight
    Rectangle {
        anchors.centerIn: parent
        width: parent.height; height: parent.height; radius: height / 2
        color: Tokens.quicklookButton
        visible: hover.hovered
    }
    SFSymbol {
        anchors.centerIn: parent
        name: tool.symbol
        pointSize: Tokens.quicklookToolGlyph
        color: Tokens.quicklookGlyph
        opacity: tap.pressed ? 0.6 : 1
    }
    HoverHandler { id: hover }
    TapHandler { id: tap; onTapped: tool.clicked() }
}
