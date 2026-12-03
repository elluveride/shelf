import QtQuick
import ShelfKit

// One Control Center tile, positioned on the 4-column grid. The blur behind it comes from shelf-glass
// (ControlCenter registers every tile rect as a separate blur rect; the effect rounds it with the same radius,
// incl. the per-size overrides generated from tokens). This draws the Golden Gate clear-glass veil: a neutral grey
// that darkens bright wallpaper and lightens dark wallpaper, plus a thin bright rim on the top and bottom edges.
Item {
    id: tile
    readonly property bool isTile: true
    property int col: 0
    property int row: 0
    property int cols: 1
    property int rows: 1
    property real fixedHeight: 0
    property real widthOverride: 0
    property real yOverride: -1
    property real radius: Math.min(height / 2, Tokens.controlCenterCell / 2)
    property bool editing: false
    property bool removable: true
    property bool hollow: false          // edit-mode empty slot: glass only
    default property alias content: body.data
    readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
    readonly property real gridW: Tokens.controlCenterColumns * step - Tokens.controlCenterGap

    width: widthOverride > 0 ? widthOverride : cols * step - Tokens.controlCenterGap
    height: fixedHeight > 0 ? fixedHeight : rows * step - Tokens.controlCenterGap
    x: widthOverride > 0 ? (gridW - width) / 2 : col * step
    y: yOverride >= 0 ? yOverride : row * step

    Rectangle {
        anchors.fill: parent
        radius: tile.radius
        color: Tokens.reduceTransparency ? Qt.rgba(Tokens.ccVeil.r, Tokens.ccVeil.g, Tokens.ccVeil.b, 0.92) : Tokens.ccVeil
    }
    GlassRim {   // 0.5 pt specular line along the top and bottom edges (ref: L 196 against an interior of 83)
        anchors.fill: parent
        radius: tile.radius
        lightX: 0; lightY: -1
        rimWidth: Tokens.controlCenterRimWidth * 2
        glowWidth: 1
        base: 0.0
        strength: 1.0
        glow: 0.0
        color: Tokens.ccRim
    }
    MouseArea { anchors.fill: parent }   // swallow clicks so the background catcher doesn't close CC
    Item { id: body; anchors.fill: parent; visible: !tile.hollow }
    Rectangle {   // edit-mode remove badge, centred on the corner arc
        visible: tile.editing && tile.removable && !tile.hollow
        width: Tokens.controlCenterBadge; height: width; radius: width / 2
        x: Tokens.controlCenterBadgeX - width / 2; y: Tokens.controlCenterBadgeY - height / 2
        color: Tokens.ccBadge
        Rectangle { anchors.centerIn: parent; width: 8; height: 1.5; radius: 0.75; color: Tokens.ccLabel }
    }
}
