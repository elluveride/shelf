import QtQuick
import ShelfKit

// One Setup Assistant page: the card (Main.qml) draws its icon, title and subtitle above it, and the Continue button
// text below. Content goes inside, sized to the card's content column.
Item {
    property string symbol
    property string title
    property string subtitle
    property string continueText: qsTr("Continue")
    property bool canContinue: true
    property bool headerVisible: true
}
