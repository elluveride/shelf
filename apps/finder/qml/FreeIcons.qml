import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Icon view of a folder whose icons were moved by hand (Browser.places): each one where it was put, new ones in the first free
// place of the grid. View > Clean Up moves them to the nearest places of the grid.
Flickable {
    id: grid
    required property var browser
    required property var folder
    clip: true
    focus: true
    boundsBehavior: Flickable.StopAtBounds
    readonly property real side: Tokens.finderGridSide
    readonly property real cellWidth: browser.iconCellWidth
    readonly property real cellHeight: Tokens.finderIconCellHeight + browser.iconSize - Tokens.finderIconSize
    readonly property int cols: Math.max(1, Math.floor((width - 2 * side) / cellWidth))
    readonly property real dpr: Screen.devicePixelRatio
    readonly property bool focused: activeFocus && !!browser && browser.window.active
    readonly property color pillColor: focused ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : Tokens.finderLabelInactive
    readonly property Flickable scroller: grid
    readonly property var model: folder        // for the cells
    topMargin: Tokens.finderGridTop; bottomMargin: Tokens.finderGridTop
    contentWidth: Math.max(width, extent.width)
    contentHeight: extent.height
    C.ScrollBar.vertical: FinderScrollBar {}
    SmoothWheel { flick: grid }

    property var spots: []        // row -> point
    property size extent: Qt.size(0, 0)
    function slot(i) { return Qt.point(side + (i % cols) * cellWidth, Math.floor(i / cols) * cellHeight) }
    function overlaps(a, b) { return Math.abs(a.x - b.x) < cellWidth * 0.75 && Math.abs(a.y - b.y) < cellHeight * 0.75 }
    function layOut() {
        const out = [], later = []
        let next = 0, w = 0, h = 0
        for (let i = 0; i < folder.count; ++i) {
            const p = browser.places[browser.placeKey(folder.urlAt(i))]
            if (p) out[i] = Qt.point(p[0], p[1]); else later.push(i)
        }
        const taken = out.filter(p => !!p)
        for (const i of later) {
            while (taken.some(p => overlaps(p, slot(next)))) ++next
            out[i] = slot(next++)
        }
        for (const p of out) { w = Math.max(w, p.x + cellWidth); h = Math.max(h, p.y + cellHeight) }
        spots = out
        extent = Qt.size(w, h)
    }
    // all of them, or the selected ones: to the nearest place of the grid that is free, the upper left ones first
    function cleanUp() {
        const chosen = browser.selectionCount > 0, p = {}, used = {}, move = []
        const near = (q) => Math.max(0, Math.round(q.y / cellHeight)) * cols + Math.max(0, Math.min(cols - 1, Math.round((q.x - side) / cellWidth)))
        for (let i = 0; i < spots.length; ++i) {
            const url = folder.urlAt(i)
            if (chosen && !browser.isSelected(url)) {
                p[browser.placeKey(url)] = [spots[i].x, spots[i].y]
                for (let s = 0; s <= near(spots[i]) + cols + 1; ++s) if (overlaps(spots[i], slot(s))) used[s] = true
            } else move.push([url, spots[i]])
        }
        move.sort((a, b) => Math.round(a[1].y / cellHeight) - Math.round(b[1].y / cellHeight) || a[1].x - b[1].x)
        for (const [url, q] of move) {
            const want = near(q)
            let best = -1, far = Infinity
            for (let s = 0; s < want + cols * 2 + move.length + spots.length; ++s) {
                if (used[s]) continue
                const at = slot(s), d = (at.x - q.x) * (at.x - q.x) + (at.y - q.y) * (at.y - q.y)
                if (d < far) { far = d; best = s }
            }
            used[best] = true
            p[browser.placeKey(url)] = [slot(best).x, slot(best).y]
        }
        browser.setPlaces(p)
    }
    onColsChanged: Qt.callLater(layOut)
    Component.onCompleted: { layOut(); contentItem.z = 1 }
    Connections { target: grid.browser; function onPlacesChanged() { grid.layOut() } }
    Connections {
        target: grid.folder
        function onModelReset() { Qt.callLater(grid.layOut) }
        function onRowsInserted() { Qt.callLater(grid.layOut) }
        function onRowsRemoved() { Qt.callLater(grid.layOut) }
        function onDataChanged() { Qt.callLater(grid.layOut) }
    }
    function revealRow(row) {
        const p = spots[row]
        if (!p) return
        const least = -topMargin, most = Math.max(least, contentHeight + bottomMargin - height)
        contentY = Math.max(least, Math.min(most, Math.min(p.y, Math.max(contentY, p.y + cellHeight - height))))
    }
    function iconItem(url) { const c = cells.itemAt(folder.indexOfUrl(url)); return c ? c.icon : null }

    Repeater {
        id: cells
        model: grid.folder
        delegate: IconCell {
            required property int index
            view: grid
            browser: grid.browser
            row: index
            x: grid.spots[index] ? grid.spots[index].x : 0
            y: grid.spots[index] ? grid.spots[index].y : 0
            visible: !!grid.spots[index]
            width: grid.cellWidth; height: grid.cellHeight
        }
    }

    MouseArea {   // the background: deselect, rubber band, menu (below the cells, see IconView)
        parent: grid
        anchors.fill: parent
        z: 0
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        property point start
        property var base: ({})
        property bool banding: false
        onPressed: (m) => {
            grid.forceActiveFocus()
            if (!(m.modifiers & (Qt.ShiftModifier | Qt.MetaModifier | Qt.ControlModifier))) grid.browser.selectOnly("")
            base = grid.browser.selection
            start = Qt.point(m.x + grid.contentX, m.y + grid.contentY)
            banding = m.button === Qt.LeftButton
            if (m.button === Qt.RightButton) grid.browser.showMenu(m.x, m.y, "background")
        }
        onReleased: { banding = false; band.visible = false }
        onCanceled: { banding = false; band.visible = false }
        onPositionChanged: (m) => {
            if (!banding) return
            const x = m.x + grid.contentX, y = m.y + grid.contentY
            const x0 = Math.min(start.x, x), x1 = Math.max(start.x, x), y0 = Math.min(start.y, y), y1 = Math.max(start.y, y)
            band.x = x0 - grid.contentX; band.y = y0 - grid.contentY; band.width = x1 - x0; band.height = y1 - y0
            band.visible = band.width > 3 || band.height > 3
            const s = Object.assign({}, base)
            grid.spots.forEach((p, i) => { if (p.x < x1 && p.x + grid.cellWidth > x0 && p.y < y1 && p.y + grid.cellHeight > y0) s[grid.folder.urlAt(i)] = true })
            grid.browser.selection = s
        }
    }
    Rectangle {
        id: band
        parent: grid
        visible: false
        color: Qt.rgba(0.5, 0.5, 0.5, 0.15)
        border.width: 1
        border.color: Qt.rgba(0.5, 0.5, 0.5, 0.5)
    }
    DropArea {
        id: gridDrop
        parent: grid
        anchors.fill: parent
        z: -2
        keys: ["text/uri-list"]
        onContainsDragChanged: grid.browser.springOver(gridDrop, "")
        onDropped: (d) => {
            if (!grid.browser.moveIcons(d, d.x + grid.contentX, d.y + grid.contentY, (row) => grid.spots[row]))
                grid.browser.dropOnto(d, grid.browser.writable ? grid.browser.location : "")
        }
    }
    EmptyState { parent: grid; browser: grid.browser; model: grid.folder }

    TypeSelect { id: typeSelect; browser: grid.browser; model: grid.folder }
    function toward(row, dx, dy) {   // the nearest icon on that side
        const from = spots[row]
        let best = row, far = Infinity
        spots.forEach((p, i) => {
            const along = (p.x - from.x) * dx + (p.y - from.y) * dy, across = Math.abs((p.x - from.x) * dy) + Math.abs((p.y - from.y) * dx)
            if (i !== row && along > 1 && along + 2 * across < far) { far = along + 2 * across; best = i }
        })
        return best
    }
    Keys.onPressed: (e) => {
        const cur = grid.browser.cursorRow(), n = grid.folder.count
        const plain = !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier | Qt.ControlModifier))
        const ways = { [Qt.Key_Right]: [1, 0], [Qt.Key_Left]: [-1, 0], [Qt.Key_Down]: [0, 1], [Qt.Key_Up]: [0, -1] }
        let next = -1
        if (ways[e.key] && plain) next = cur < 0 ? 0 : toward(cur, ways[e.key][0], ways[e.key][1])
        else if (e.key === Qt.Key_Home) next = 0
        else if (e.key === Qt.Key_End) next = n - 1
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { grid.browser.startRename(); e.accepted = true; return }
        else if (e.key === Qt.Key_Space && plain && typeSelect.typed === "") { grid.browser.quickLook(); e.accepted = true; return }
        else if (e.key === Qt.Key_Escape) { grid.browser.selectOnly(""); e.accepted = true; return }
        else { e.accepted = typeSelect.feed(e); return }
        if (next >= 0 && next < n) grid.browser.selectRow(next, e.modifiers & Qt.ShiftModifier)
        e.accepted = true
    }
}
