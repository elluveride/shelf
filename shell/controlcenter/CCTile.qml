import QtQuick
import ShelfKit

// One Control Center tile, positioned on the 4-column grid. The glass behind it comes from shelf-glass
// (ControlCenter registers every tile rect as a separate blur rect); this draws the tint, rim and specular.
Item {
    id: tile
    readonly property bool isTile: true
    property int col: 0
    property int row: 0
    property int cols: 1
    property int rows: 1
    property real fixedHeight: 0
    property real widthOverride: 0
    default property alias content: body.data
    readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
    readonly property real gridW: Tokens.controlCenterColumns * step - Tokens.controlCenterGap

    width: widthOverride > 0 ? widthOverride : cols * step - Tokens.controlCenterGap
    height: fixedHeight > 0 ? fixedHeight : rows * step - Tokens.controlCenterGap
    x: widthOverride > 0 ? (gridW - width) / 2 : col * step
    y: row * step + (fixedHeight > 0 ? 6 : 0)

    Capsule { anchors.fill: parent; radius: Math.min(31, height / 2); clear: true }
    MouseArea { anchors.fill: parent }   // swallow clicks so the background catcher doesn't close CC
    Item { id: body; anchors.fill: parent }
}
