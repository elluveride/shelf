import QtQuick
import ShelfKit

// One Control Center tile, positioned on the 4-column grid. The blur behind it comes from shelf-glass
// (ControlCenter registers every tile rect as a separate blur rect; the effect rounds it with the same radius,
// incl. the per-size overrides generated from tokens). This draws the Golden Gate clear-glass veil: a neutral grey
// that darkens bright wallpaper and lightens dark wallpaper, plus a thin bright rim on the top and bottom edges.
// Edit mode: a 20 pt remove badge on the corner arc; the tile can be dragged (it follows the pointer through a
// Translate, never by changing the model mid-drag) and the grid snaps it on release.
Item {
    id: tile
    readonly property bool isTile: true
    property string controlId
    property int col: 0
    property int row: 0
    property int cols: 1
    property int rows: 1
    property real fixedHeight: 0
    property real widthOverride: 0
    property real yOverride: -1
    property real radius: cols === 2 && rows === 2 ? Tokens.controlCenterNowPlayingRadius
                        : cols === Tokens.controlCenterColumns && rows === 1 ? Tokens.controlCenterSliderRadius
                        : Math.min(height / 2, Tokens.controlCenterCell / 2)
    property bool editing: false
    property bool removable: true
    property bool hollow: false          // edit-mode empty slot: glass only
    property bool dragging: false
    property real dragX: 0
    property real dragY: 0
    default property alias content: body.data
    readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
    readonly property real gridW: Tokens.controlCenterColumns * step - Tokens.controlCenterGap
    signal removeRequested()
    signal dragMoved()
    signal dropped()

    width: widthOverride > 0 ? widthOverride : cols * step - Tokens.controlCenterGap
    height: fixedHeight > 0 ? fixedHeight : rows * step - Tokens.controlCenterGap
    x: widthOverride > 0 ? (gridW - width) / 2 : col * step
    y: yOverride >= 0 ? yOverride : row * step
    z: dragging ? 10 : 0
    transform: Translate { x: tile.dragX; y: tile.dragY }

    Rectangle {
        anchors.fill: parent
        radius: tile.radius
        color: Tokens.reduceTransparency ? Tokens.ccReducedFill : Tokens.ccVeil
    }
    CapsuleStroke {   // the dark hairline at the ends lies just outside the tile (the still)
        visible: !Tokens.reduceTransparency
        radius: tile.radius
        soft: Tokens.ccTileOutline; along: 0; ends: Tokens.controlCenterSideHair
    }
    GlassRim {   // bright line along the top and bottom edges with a soft glow under it
        anchors.fill: parent
        radius: tile.radius
        lightX: 0; lightY: -1
        rimWidth: Tokens.controlCenterRimWidth * 2
        glowWidth: Tokens.controlCenterRimGlowWidth
        base: 0.0
        strength: 1.0
        glow: Tokens.controlCenterRimGlow
        color: Tokens.ccTileRim
    }
    MouseArea { anchors.fill: parent }   // swallow clicks so the background catcher doesn't close CC
    Item { id: body; anchors.fill: parent; visible: !tile.hollow; enabled: !tile.editing }
    MouseArea {   // edit mode: drag to rearrange
        anchors.fill: parent
        enabled: tile.editing && tile.removable && !tile.hollow
        preventStealing: true
        property point start
        onPressed: (e) => { start = mapToItem(tile.parent, e.x, e.y); tile.dragX = 0; tile.dragY = 0 }
        onPositionChanged: (e) => {
            // the press point and the pointer, both in parent space (mapToItem includes the Translate)
            const p = mapToItem(tile.parent, e.x, e.y)
            if (!tile.dragging && Math.hypot(p.x - start.x, p.y - start.y) < 4) return
            tile.dragging = true
            tile.dragX = p.x - start.x
            tile.dragY = p.y - start.y
            tile.dragMoved()
        }
        onReleased: if (tile.dragging) tile.dropped()
        onCanceled: { tile.dragging = false; tile.dragX = 0; tile.dragY = 0 }
    }
    Rectangle {   // edit-mode remove badge, centred on the corner arc
        visible: tile.editing && tile.removable && !tile.hollow && !tile.dragging
        width: Tokens.controlCenterBadge; height: width; radius: width / 2
        x: Tokens.controlCenterBadgeX - width / 2; y: Tokens.controlCenterBadgeY - height / 2
        color: Tokens.ccBadge
        Rectangle { anchors.centerIn: parent; width: 8; height: 1.5; radius: 0.75; color: Tokens.ccSliderFill }
        MouseArea { anchors { fill: parent; margins: -4 } onClicked: tile.removeRequested() }
    }
}
