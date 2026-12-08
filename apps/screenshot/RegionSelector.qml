import QtQuick
import ShelfKit
import "RegionGeometry.js" as Geometry

// Selected-portion overlay of the Cmd+Shift+5 toolbar: dims everything outside the selection, which can be dragged
// anew (press outside), moved (drag inside) or resized by its eight handles. Capturing is the toolbar's job
// (Capture button / Return); this item only edits `selection` (window coordinates).
Item {
    id: sel
    objectName: "portionSelector"
    property var selection: ({ x: 0, y: 0, width: 0, height: 0 })
    signal edited(var rect)
    signal applyRequested()

    readonly property real minSize: Tokens.screenshotMinSelection
    function edit(r) { edited(r) }

    // dim outside the selection: four bands
    Rectangle { color: Tokens.screenshotDim; x: 0; y: 0; width: sel.width; height: sel.selection.y }
    Rectangle { color: Tokens.screenshotDim; x: 0; y: sel.selection.y + sel.selection.height; width: sel.width
                height: Math.max(0, sel.height - y) }
    Rectangle { color: Tokens.screenshotDim; x: 0; y: sel.selection.y; width: sel.selection.x; height: sel.selection.height }
    Rectangle { color: Tokens.screenshotDim; x: sel.selection.x + sel.selection.width; y: sel.selection.y
                width: Math.max(0, sel.width - x); height: sel.selection.height }

    // press outside the selection: draw a new one
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.CrossCursor
        property real x0: 0
        property real y0: 0
        onPressed: mouse => { x0 = mouse.x; y0 = mouse.y; sel.edit(Geometry.rect(x0, y0, mouse.x, mouse.y)) }
        onPositionChanged: mouse => {
            if (pressed)
                sel.edit(Geometry.rect(x0, y0, Math.max(0, Math.min(sel.width, mouse.x)), Math.max(0, Math.min(sel.height, mouse.y))))
        }
    }

    Rectangle {
        id: frame
        objectName: "portionFrame"
        x: sel.selection.x; y: sel.selection.y; width: sel.selection.width; height: sel.selection.height
        color: "transparent"
        border.width: Tokens.screenshotSelectionOutlineWidth
        border.color: Tokens.screenshotSelectionOutline
        // drag inside: move
        MouseArea {
            anchors.fill: parent
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property point p0
            property var r0
            onPressed: mouse => { p0 = mapToItem(sel, mouse.x, mouse.y); r0 = sel.selection }
            onPositionChanged: mouse => {
                if (!pressed) return
                const p = mapToItem(sel, mouse.x, mouse.y)
                sel.edit(Geometry.moved(r0, p.x - p0.x, p.y - p0.y, sel.width, sel.height))
            }
            onDoubleClicked: sel.applyRequested()
        }
    }

    // a fixed model: the handles must survive selection changes while one of them is being dragged
    Repeater {
        model: ["tl", "t", "tr", "r", "br", "b", "bl", "l"]
        delegate: Rectangle {
            id: handle
            required property string modelData
            readonly property var pos: Geometry.handles(sel.selection).find(h => h.edge === modelData)
            objectName: "handle-" + modelData
            width: Tokens.screenshotHandleSize; height: width; radius: width / 2
            x: pos.x - width / 2; y: pos.y - height / 2
            color: Tokens.screenshotHandleFill
            border.width: Tokens.screenshotSelectionOutlineWidth
            border.color: Tokens.screenshotHandleOutline
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Tokens.screenshotHandleSize / 2   // easier to grab than the dot itself
                readonly property string edge: handle.modelData
                cursorShape: edge === "l" || edge === "r" ? Qt.SizeHorCursor : edge === "t" || edge === "b" ? Qt.SizeVerCursor
                           : edge === "tl" || edge === "br" ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                property point p0
                property var r0
                onPressed: mouse => { p0 = mapToItem(sel, mouse.x, mouse.y); r0 = sel.selection }
                onPositionChanged: mouse => {
                    if (!pressed) return
                    const p = mapToItem(sel, mouse.x, mouse.y)
                    sel.edit(Geometry.resized(r0, edge, p.x - p0.x, p.y - p0.y, sel.minSize, sel.width, sel.height))
                }
            }
        }
    }
}
