import QtQuick
import ShelfKit

// The small dark discs at the left of the Quick Look title bar (close, full screen).
Rectangle {
    id: disc
    property string symbol
    signal clicked()
    width: Tokens.quicklookCloseDiscSize
    height: width
    radius: width / 2
    color: Tokens.quicklookCloseDisc
    opacity: tap.pressed ? 0.7 : 1
    SFSymbol {
        anchors.centerIn: parent
        name: disc.symbol
        pointSize: disc.width * 0.62
        color: Tokens.quicklookCloseGlyph
    }
    TapHandler { id: tap; onTapped: disc.clicked() }
}
