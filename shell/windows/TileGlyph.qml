import QtQuick
import ShelfKit

// A window arrangement as a small screen: outlined, with the tiles filled in. `tiles`: [x, y, w, h] in fractions; the
// first one is where this window goes (solid), the rest are other windows (lighter).
Rectangle {
    id: g
    property var tiles: []
    property color ink: Tokens.labelPrimary
    width: Tokens.tileMenuIconWidth; height: Tokens.tileMenuIconHeight
    radius: Tokens.tileMenuIconRadius
    color: "transparent"
    border.width: 1
    border.color: ink
    readonly property real areaW: width - 2 * Tokens.tileMenuIconInset
    readonly property real areaH: height - 2 * Tokens.tileMenuIconInset
    Repeater {
        model: g.tiles
        Rectangle {
            required property var modelData
            required property int index
            readonly property real gap: Tokens.tileMenuIconGap / 2
            x: Tokens.tileMenuIconInset + modelData[0] * g.areaW + (modelData[0] > 0 ? gap : 0)
            y: Tokens.tileMenuIconInset + modelData[1] * g.areaH + (modelData[1] > 0 ? gap : 0)
            width: modelData[2] * g.areaW - (modelData[2] < 1 ? gap : 0)
            height: modelData[3] * g.areaH - (modelData[3] < 1 ? gap : 0)
            radius: Tokens.tileMenuIconRadius - Tokens.tileMenuIconInset
            color: g.ink
            opacity: index === 0 ? 1 : 0.45
        }
    }
}
