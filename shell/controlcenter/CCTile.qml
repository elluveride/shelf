import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// One Control Center tile: its own top-right anchored layer surface with "shelf-cc-tile" glass (radius 31).
Window {
    id: tile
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
    color: "transparent"
    title: "shelf-cc-tile"
    visible: false

    function margins() {
        const gx = widthOverride > 0 ? (gridW - width) / 2 : (Tokens.controlCenterColumns - col - cols) * step
        return { top: Math.round(Tokens.menuBarHeight + Tokens.controlCenterTopGap + row * step + (fixedHeight > 0 ? 6 : 0)),
                 right: Math.round(Tokens.controlCenterRightMargin + gx) }
    }
    Component.onCompleted: {
        LayerShell.configure(tile, "shelf-cc-tile", ["top", "right"], -1, "overlay", "none", margins())
        visible = Qt.binding(() => ShellState.controlCenterOpen)
    }
    onVisibleChanged: if (visible) { body.opacity = 0; body.scale = Tokens.popoverScaleFrom; appear.restart() }

    Capsule { anchors.fill: parent; radius: Math.min(31, height / 2); clear: true }
    Item {
        id: body
        anchors.fill: parent
        ParallelAnimation {
            id: appear
            NumberAnimation { target: body; property: "opacity"; to: 1; duration: Tokens.popoverDuration; easing.type: Easing.OutCubic }
            NumberAnimation { target: body; property: "scale"; to: 1; duration: Tokens.popoverDuration; easing.type: Easing.OutCubic }
        }
    }
}
