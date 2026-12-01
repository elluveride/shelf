import QtQuick
import ShelfKit
import ShelfShell

// Desktop widget card: the wallpaper colour under it, darkened, at partial opacity, with a soft rim.
Item {
    id: card
    property url wallpaper
    property size screenSize
    property real span: 1
    default property alias content: inner.data
    width: Tokens.widgetsSmall * span + Tokens.widgetsGap * (span - 1)
    height: Tokens.widgetsSmall

    readonly property color under: {
        const p = card.mapToItem(null, 0, 0)
        return ShellState.imageColor(wallpaper, p.x / screenSize.width, p.y / screenSize.height,
                                     width / screenSize.width, height / screenSize.height)
    }
    Rectangle {
        anchors.fill: parent
        radius: Tokens.widgetRadius
        color: Qt.rgba(card.under.r * 0.62, card.under.g * 0.55, card.under.b * 0.48, 0.72)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.22)
    }
    Item { id: inner; anchors.fill: parent; anchors.margins: 14 }
}
