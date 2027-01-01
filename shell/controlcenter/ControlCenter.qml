import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Control Center (IDEA.md 5.3). Golden Gate: no container panel; every module is its own clear-glass tile
// floating under the menu bar. Grid 4 x 64 pt cells, 12 pt gaps, 14.5 pt right margin (SPEC-cc-menus-switcher.md 1).
// White ink in both appearances. The layout comes from CCLayout (persisted JSON). "Edit Controls" enters edit mode
// (ref -Control-Center-Edit.png): remove badges, two rows of empty slots, the controls gallery on the left; tiles
// are dragged around (grid snapping on release) and gallery controls dragged in or clicked to add.
// One full-screen "shelf-cc" surface below the menu bar: shelf-glass draws a rounded glass tile for every
// separate rect of its blur region, and clicks outside the tiles close it.
Window {
    id: cc
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-cc"
    visible: false
    readonly property color ink: Tokens.ccLabel
    readonly property color ink2: Tokens.ccLabelSecondary
    readonly property bool editing: CCLayout.editing
    readonly property real step: Tokens.controlCenterCell + Tokens.controlCenterGap
    // drag in progress (a tile or a gallery control): where the grid would snap it, {col,row,cols,rows} or null
    property var dropTarget: null
    onEditingChanged: Qt.callLater(syncBlur)

    Binding { target: CCLayout; property: "columns"; value: Tokens.controlCenterColumns }
    Binding { target: CCLayout; property: "absent"; value: ShellSettings.onlyPresent ? SystemStatus.absent : [] }
    Binding { target: CCLayout; property: "extras"; value: SystemStatus.hasKeyLight ? ["keylight"] : [] }
    Connections { target: CCLayout; function onItemsChanged() { Qt.callLater(cc.syncBlur) } }
    // org.shelf.Shell.EditControlCenter (Settings > Menu Bar > Add Controls…)
    Connections { target: ShellState; function onControlCenterEditRequested() { Qt.callLater(() => CCLayout.editing = true) } }

    Component.onCompleted: {
        LayerShell.configure(cc, "shelf-cc", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => motion.shown)
    }
    // macOS 27 (SPEC-desktop-motion.md 3): the tiles arrive a touch too large, all together about their middle, and settle
    // while they fade in; they fade out in place. Their glass follows (PanelMotion -> SetSurfaceMotion).
    PanelMotion {
        id: motion
        window: cc
        target: grid
        open: ShellState.controlCenterOpen
        inRole: Tokens.reduceMotion ? "fade" : "glassFade"
        fadeCurve: "glassFade"; zoomCurve: "glassFade"
        outRole: inRole; outCurve: "glassFade"
        scaleFrom: Tokens.ccScaleFrom
        fromFirstFrame: true
        onOpenChanged: if (open) keys.forceActiveFocus(); else { CCLayout.editing = false; ControlDetails.open = "" }
    }
    onVisibleChanged: if (visible) { syncBlur(); keys.forceActiveFocus() }
    readonly property bool detailOpen: ControlDetails.open !== ""

    // A tile opens up (SPEC-desktop-motion.md 13): the module's panel starts as the tile, glides to the top of the grid while
    // it takes its full size, and the grid fades in place under it. Going back takes one frame, so a click while it still
    // grows is back at once too. Opened from the menu bar (no tile), or with Reduce Motion: it is simply there.
    property rect tileFrom: Qt.rect(0, 0, 0, 0)
    property real grown: 1
    property real gridShown: 1
    readonly property bool growing: detailOpen && (grown < 1 || gridShown > 0)
    // right to left the panel stands under its button, at the left; its tiles are not mirrored (their layout is saved by column)
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft
    readonly property rect detailRect: {
        const f = tileFrom, p = grown
        return Qt.rect(f.x + (grid.x - f.x) * p, f.y + (grid.y - f.y) * p,
                       f.width + (detail.width - f.width) * p, f.height + (detail.height - f.height) * p)
    }
    ParallelAnimation {
        id: openUp
        MotionAnimation { target: cc; property: "grown"; to: 1; role: "ccExpand"; curve: "ccExpand" }
        MotionAnimation { target: cc; property: "gridShown"; to: 0; role: "ccExpandFade"; curve: "ccExpandFade" }
    }
    FirstFrame { id: openStart; window: cc; onReady: openUp.restart() }   // building the module's panel ate the first steps
    function openDetail(kind, tile) {
        tileFrom = Qt.rect(grid.x + tile.x, grid.y + tile.y, tile.width, tile.height)
        ControlDetails.open = kind
        if (Tokens.reduceMotion || !detailOpen) return
        grown = 0
        gridShown = 0.99     // not 1: the module's content would be left undrawn, and its first drawing would stall the second frame
        openStart.wait()
    }
    onDetailRectChanged: if (growing) syncBlur()
    onGridShownChanged: syncOthers()
    onDetailOpenChanged: {
        if (!detailOpen) {
            openStart.stop()
            openUp.stop()
            grown = 1
            gridShown = 1
        } else if (!openUp.running) {
            gridShown = 0
        }
        syncOthers()
        Qt.callLater(syncBlur)
    }
    function syncOthers() {
        const r = detailRect
        LayerShell.setOtherGlassTilesOpacity(cc, r.x + r.width / 2, r.y + r.height / 2, growing ? gridShown : 1)
    }
    function syncBlur() {
        const rects = []
        if (detailOpen) {
            const d = detailRect
            rects.push(d)
            if (growing && gridShown > 0) {   // tiles it lies over are under its own glass; touching rects would become one tile
                for (let i = 0; i < grid.children.length; ++i) {
                    const t = grid.children[i], x = grid.x + t.x, y = grid.y + t.y
                    if (t.isTile && t.visible && (x > d.x + d.width + 1 || x + t.width < d.x - 1 || y > d.y + d.height + 1 || y + t.height < d.y - 1))
                        rects.push(Qt.rect(x, y, t.width, t.height))
                }
            }
            LayerShell.setBlurRects(cc, rects)
            return
        }
        for (let i = 0; i < grid.children.length; ++i) {
            const t = grid.children[i]
            if (t.isTile && t.visible) rects.push(Qt.rect(grid.x + t.x + (t.dragX || 0), grid.y + t.y + (t.dragY || 0), t.width, t.height))
        }
        if (gallery.visible) {
            const g = Qt.rect(gallery.x, gallery.y, gallery.width, gallery.height)
            rects.push(g)
            // the dragged gallery proxy gets its own glass once it is clear of the panel (overlapping rects would
            // merge into one blur group and lose their rounding)
            if (proxy.visible && proxy.x > g.x + g.width) rects.push(Qt.rect(proxy.x, proxy.y, proxy.width, proxy.height))
        }
        LayerShell.setBlurRects(cc, rects)
    }

    // grid snapping: the cell a tile/proxy whose top-left is at (px, py) (window coordinates) lands on
    function snapTarget(id, px, py, cols, rows) {
        const c = Math.round((px - grid.x) / step), r = Math.round((py - grid.y) / step)
        const cc0 = Math.max(0, Math.min(Tokens.controlCenterColumns - cols, c)), r0 = Math.max(0, r)
        // same-size tile exactly there = swap
        for (const it of CCLayout.items)
            if (it.id !== id && it.col === cc0 && it.row === r0 && it.cols === cols && it.rows === rows && CCLayout.contains(id))
                return { col: cc0, row: r0, cols: cols, rows: rows }
        if (CCLayout.canPlace(id, cc0, r0)) return { col: cc0, row: r0, cols: cols, rows: rows }
        const p = CCLayout.nearestFree(id, cc0, r0)
        return p.x < 0 ? null : { col: p.x, row: p.y, cols: cols, rows: rows }
    }
    // a gallery drop counts only near the grid (its area incl. the empty edit rows, plus half a cell around it)
    function overGrid(px, py, w, h) {
        const cx = px + w / 2, cy = py + h / 2
        return cx > grid.x - step / 2 && cx < grid.x + grid.width + step / 2
            && cy > grid.y - step / 2 && cy < grid.y + (CCLayout.usedRows + grid.emptyRows) * step + step / 2
    }

    // outside a module's detail: back to the grid first (macOS), then closed
    MouseArea { anchors.fill: parent; onPressed: if (cc.detailOpen) ControlDetails.open = ""; else ShellState.controlCenterOpen = false }
    WheelHandler {   // more rows than the display has room for
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        enabled: grid.most > 0 && !cc.detailOpen && cc.dropTarget === null
        target: null
        onWheel: (e) => { if (point.position.x > grid.x - cc.step / 2) grid.scrolled = Math.max(0, Math.min(grid.most, grid.scrolled - (e.pixelDelta.y || e.angleDelta.y / 120 * cc.step))) }
    }
    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: if (cc.detailOpen) ControlDetails.open = ""; else if (cc.editing) CCLayout.editing = false; else ShellState.controlCenterOpen = false
    }

    Item {   // the module's panel
        x: cc.detailRect.x; y: cc.detailRect.y; z: 1
        width: cc.detailRect.width; height: cc.detailRect.height
        visible: cc.detailOpen
        Rectangle { anchors.fill: parent; radius: Tokens.ccDetailRadius
                    color: Tokens.reduceTransparency ? Tokens.ccReducedFill : Tokens.ccVeil }
        GlassRim {
            anchors.fill: parent; radius: Tokens.ccDetailRadius
            lightX: 0; lightY: -1; rimWidth: Tokens.controlCenterRimWidth * 2; glowWidth: 1; base: 0.0; strength: 1.0; glow: 0.0
            color: Tokens.ccRim
        }
        Item {
            anchors.fill: parent
            clip: cc.growing
            opacity: 1 - (cc.growing ? cc.gridShown : 0)   // the content is at its final width all along and comes in as the grid goes
            CCDetail {
                id: detail
                ink: cc.ink; ink2: cc.ink2
                onHeightChanged: Qt.callLater(cc.syncBlur)
                onKeyboardReleased: keys.forceActiveFocus()
            }
        }
    }

    Item {
        id: grid
        visible: !cc.detailOpen || (cc.growing && cc.gridShown > 0)
        enabled: !cc.detailOpen
        readonly property real shown: cc.detailOpen ? cc.gridShown : 1
        width: Tokens.controlCenterColumns * cc.step - Tokens.controlCenterGap
        // on a small display: at least one empty row, and the wheel moves all of it (scrolled)
        readonly property int emptyRows: Math.max(1, Math.min(Tokens.controlCenterEditEmptyRows, Math.floor((cc.height - Tokens.controlCenterTopGap) / cc.step) - CCLayout.usedRows))
        readonly property real shownHeight: cc.editing ? (CCLayout.usedRows + emptyRows) * cc.step : editButton.y + editButton.height + Tokens.controlCenterGap
        readonly property real most: Math.max(0, Tokens.controlCenterTopGap + shownHeight - cc.height)
        property real scrolled: 0
        onMostChanged: scrolled = Math.min(scrolled, most)
        onYChanged: Qt.callLater(cc.syncBlur)
        height: (CCLayout.usedRows + (cc.editing ? emptyRows : 1)) * cc.step
        x: cc.mirrored ? Tokens.controlCenterRightMargin : cc.width - width - Tokens.controlCenterRightMargin
        y: Tokens.controlCenterTopGap - scrolled

        Repeater {   // edit mode: every free cell down to two rows below the last tile is an empty 64 pt slot
            model: cc.editing ? CCLayout.freeCells(CCLayout.usedRows + grid.emptyRows) : []
            CCTile {
                required property var modelData
                col: modelData.col; row: modelData.row
                hollow: true
                Component.onCompleted: Qt.callLater(cc.syncBlur)
                Component.onDestruction: Qt.callLater(cc.syncBlur)
            }
        }
        Rectangle {   // snap target while dragging
            visible: cc.dropTarget !== null
            readonly property var t: cc.dropTarget || { col: 0, row: 0, cols: 1, rows: 1 }
            x: t.col * cc.step; y: t.row * cc.step; z: 5
            width: t.cols * cc.step - Tokens.controlCenterGap; height: t.rows * cc.step - Tokens.controlCenterGap
            radius: t.cols === 2 && t.rows === 2 ? Tokens.controlCenterNowPlayingRadius
                  : t.cols === Tokens.controlCenterColumns ? Tokens.controlCenterSliderRadius : Math.min(height / 2, Tokens.controlCenterCell / 2)
            color: "transparent"
            border.width: Tokens.controlCenterRimWidth * 4
            border.color: Tokens.ccRim
        }
        Repeater {
            model: CCLayout.items
            CCTile {
                id: tile
                required property var modelData
                controlId: modelData.id
                col: modelData.col; row: modelData.row; cols: modelData.cols; rows: modelData.rows
                editing: cc.editing
                // each on its own: the grid's opacity belongs to PanelMotion. The tile that opens is the panel now.
                opacity: grid.shown === 1 ? 1 : x + grid.x === cc.tileFrom.x && y + grid.y === cc.tileFrom.y ? 0 : grid.shown
                CCControl {
                    controlId: tile.controlId; ink: cc.ink; ink2: cc.ink2
                    onDetailRequested: (kind) => { if (!cc.editing) cc.openDetail(kind, tile) }
                }
                onRemoveRequested: { const id = controlId; Qt.callLater(() => CCLayout.remove(id)) }
                onDragMoved: {
                    cc.dropTarget = cc.snapTarget(controlId, grid.x + x + dragX, grid.y + y + dragY, cols, rows)
                    cc.syncBlur()
                }
                onDropped: {
                    const t = cc.dropTarget, id = controlId
                    cc.dropTarget = null
                    // commit after the release handler returns: the model change rebuilds this delegate
                    if (t && (t.col !== col || t.row !== row)) Qt.callLater(() => CCLayout.move(id, t.col, t.row))
                    else { dragging = false; dragX = 0; dragY = 0; Qt.callLater(cc.syncBlur) }
                }
            }
        }
        CCTile {
            id: editButton
            visible: !cc.editing
            opacity: grid.shown
            fixedHeight: Tokens.controlCenterEditButtonHeight; widthOverride: Tokens.controlCenterEditButtonWidth
            removable: false
            yOverride: CCLayout.usedRows * cc.step - Tokens.controlCenterGap + Tokens.controlCenterEditButtonGap
            onYChanged: Qt.callLater(cc.syncBlur)
            onVisibleChanged: Qt.callLater(cc.syncBlur)
            Text { anchors { centerIn: parent; horizontalCenterOffset: -0.35; verticalCenterOffset: 1 } text: "Edit Controls"; font: Tokens.ccButtonFont; color: cc.ink }
            MouseArea { anchors.fill: parent; onClicked: CCLayout.editing = true }
        }
    }

    CCGallery {
        id: gallery
        visible: cc.editing
        width: Math.min(Tokens.controlCenterGalleryWidth, grid.x - Tokens.controlCenterGalleryGap - Tokens.controlCenterGalleryTop)
        height: Math.min(Tokens.controlCenterGalleryHeight, cc.height - 2 * Tokens.controlCenterGalleryTop)
        x: cc.mirrored ? grid.x + grid.width + Tokens.controlCenterGalleryGap : grid.x - Tokens.controlCenterGalleryGap - width
        y: Tokens.controlCenterGalleryTop
        onVisibleChanged: Qt.callLater(cc.syncBlur)
        onDone: CCLayout.editing = false
        onAddRequested: (id) => CCLayout.add(id)
        onDragStarted: (id, px, py, w, h) => {
            const info = CCLayout.info(id)
            proxy.controlId = id; proxy.cols = info.cols; proxy.rows = info.rows
            proxy.grabX = w / 2; proxy.grabY = h / 2
            proxy.x = px - proxy.grabX; proxy.y = py - proxy.grabY
            proxy.visible = true
        }
        onDragMoved: (px, py) => {
            proxy.x = px - proxy.grabX; proxy.y = py - proxy.grabY
            cc.dropTarget = cc.overGrid(proxy.x, proxy.y, proxy.width, proxy.height)
                ? cc.snapTarget(proxy.controlId, proxy.x, proxy.y, proxy.cols, proxy.rows) : null
            cc.syncBlur()
        }
        onDragEnded: {
            const t = cc.dropTarget, id = proxy.controlId
            cc.dropTarget = null
            proxy.visible = false
            if (t) Qt.callLater(() => CCLayout.add(id, t.col, t.row))
            Qt.callLater(cc.syncBlur)
        }
    }

    // a gallery control being dragged towards the grid
    Item {
        id: proxy
        visible: false
        z: 20
        property string controlId
        property int cols: 1
        property int rows: 1
        property real grabX: 0
        property real grabY: 0
        width: cols * cc.step - Tokens.controlCenterGap
        height: rows * cc.step - Tokens.controlCenterGap
        readonly property real radius: cols === 2 && rows === 2 ? Tokens.controlCenterNowPlayingRadius
                                     : cols === Tokens.controlCenterColumns ? Tokens.controlCenterSliderRadius : Math.min(height / 2, Tokens.controlCenterCell / 2)
        Rectangle { anchors.fill: parent; radius: proxy.radius; color: Tokens.ccVeil }
        GlassRim {
            anchors.fill: parent; radius: proxy.radius
            lightX: 0; lightY: -1; rimWidth: Tokens.controlCenterRimWidth * 2; glowWidth: 1; base: 0.0; strength: 1.0; glow: 0.0
            color: Tokens.ccRim
        }
        CCControl { controlId: proxy.controlId; preview: true; ink: cc.ink; ink2: cc.ink2 }
    }
}
