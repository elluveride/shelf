import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Icon view with View > Use Groups: a list of lines, each a heading or as many icons as fit. The model stays FolderModel's;
// `lines` only says which rows stand on which line.
ListView {
    id: grid
    required property var browser
    required property var folder
    readonly property var cells: folder        // rows and urls, for the cells' own use
    clip: true
    focus: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: false
    readonly property real side: Tokens.finderGridSide
    readonly property int cols: Math.max(1, Math.floor((width - 2 * side) / browser.iconCellWidth))
    readonly property real cellWidth: Math.floor((width - 2 * side) / cols)
    readonly property real cellHeight: Tokens.finderIconCellHeight + browser.iconSize - Tokens.finderIconSize
    readonly property real dpr: Screen.devicePixelRatio
    readonly property bool focused: activeFocus && !!browser && browser.window.active
    readonly property color pillColor: focused ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : Tokens.finderLabelInactive
    readonly property Flickable scroller: grid
    cacheBuffer: cellHeight * 2
    bottomMargin: Tokens.finderGridTop
    C.ScrollBar.vertical: FinderScrollBar {}
    SmoothWheel { flick: grid }

    property var lines: []
    property int revision: 0                    // an item changed in place (a tag, its size): the lines stay equal, the cells must not
    readonly property real headHeight: Tokens.finderGroupHeader + Tokens.finderIconLabelGap
    model: lines
    function layOut() {
        const at = contentY, out = []
        for (const g of folder.groups()) {
            out.push({ title: g.title, first: g.first, count: 0 })
            for (let i = 0; i < g.count; i += cols) out.push({ title: "", first: g.first + i, count: Math.min(cols, g.count - i) })
        }
        lines = out
        ++revision
        contentY = Math.min(at, Math.max(originY, contentHeight + originY - height))
    }
    onColsChanged: Qt.callLater(layOut)
    Component.onCompleted: { layOut(); contentItem.z = 1 }
    Connections {
        target: grid.folder
        function onModelReset() { Qt.callLater(grid.layOut) }
        function onRowsInserted() { Qt.callLater(grid.layOut) }
        function onRowsRemoved() { Qt.callLater(grid.layOut) }
        function onDataChanged() { Qt.callLater(grid.layOut) }
    }
    function lineOf(row) { return lines.findIndex(l => l.count > 0 && row >= l.first && row < l.first + l.count) }
    function revealRow(row) { const l = lineOf(row); if (l >= 0) positionViewAtIndex(l, ListView.Contain) }
    function cellOf(url) {
        const row = folder.indexOfUrl(url), l = lineOf(row), line = l < 0 ? null : itemAtIndex(l)
        return line ? line.cellAt(row - lines[l].first) : null
    }
    function iconItem(url) { const c = cellOf(url); return c ? c.icon : null }

    delegate: Item {
        id: line
        required property var modelData
        width: grid.width
        height: modelData.count ? grid.cellHeight : grid.headHeight
        function cellAt(i) { return row.itemAt(i) }
        GroupHeader { id: header; visible: !line.modelData.count; width: parent.width; title: line.modelData.title }
        Repeater {
            id: row
            model: line.modelData.count
            Loader {
                required property int index
                readonly property var entry: grid.revision < 0 ? ({}) : grid.folder.get(line.modelData.first + index)
                readonly property Item icon: item ? item.icon : null
                x: grid.side + index * grid.cellWidth
                active: !!entry.url
                sourceComponent: IconCell {
                    view: viewProxy
                    browser: grid.browser
                    row: line.modelData.first + index
                    width: grid.cellWidth; height: grid.cellHeight
                    url: entry.url; name: entry.name; path: entry.path; mime: entry.mime; appIcon: entry.appIcon; iconName: entry.iconName
                    isLink: entry.isLink; targetUrl: entry.targetUrl; isDir: entry.isDir; thumbable: entry.thumbable; tags: entry.tags
                }
            }
        }
    }
    Item {   // what IconCell asks of its view
        id: viewProxy
        readonly property real dpr: grid.dpr
        readonly property bool focused: grid.focused
        readonly property color pillColor: grid.pillColor
        readonly property var model: grid.folder
        function forceActiveFocus() { grid.forceActiveFocus() }
    }

    MouseArea {   // the background: deselect, rubber band, menu (below the cells, see IconView)
        id: bg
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
            start = Qt.point(m.x, m.y + grid.contentY)
            banding = m.button === Qt.LeftButton
            if (m.button === Qt.RightButton) grid.browser.showMenu(m.x, m.y, "background")
        }
        onReleased: { banding = false; band.visible = false }
        onCanceled: { banding = false; band.visible = false }
        onPositionChanged: (m) => {
            if (!banding) return
            const y = m.y + grid.contentY
            const x0 = Math.min(start.x, m.x), x1 = Math.max(start.x, m.x), y0 = Math.min(start.y, y), y1 = Math.max(start.y, y)
            band.x = x0; band.y = y0 - grid.contentY; band.width = x1 - x0; band.height = y1 - y0
            band.visible = band.width > 3 || band.height > 3
            const s = Object.assign({}, base)
            const c0 = Math.max(0, Math.floor((x0 - grid.side) / grid.cellWidth)), c1 = Math.floor((x1 - grid.side) / grid.cellWidth)
            let top = grid.originY
            for (const l of grid.lines) {
                const h = l.count ? grid.cellHeight : grid.headHeight
                if (l.count && top < y1 && top + h > y0)
                    for (let c = c0; c <= c1 && c < l.count; ++c) s[grid.folder.urlAt(l.first + c)] = true
                top += h
            }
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
        onDropped: (d) => grid.browser.dropOnto(d, grid.browser.writable ? grid.browser.location : "")
    }
    EmptyState { parent: grid; browser: grid.browser; model: grid.folder }

    TypeSelect { id: typeSelect; browser: grid.browser; model: grid.folder }
    function below(row, step) {   // the item above or under it, across headings
        let l = lineOf(row)
        if (l < 0) return 0
        const col = row - lines[l].first
        do l += step; while (l >= 0 && l < lines.length && !lines[l].count)
        return l < 0 || l >= lines.length ? row : lines[l].first + Math.min(col, lines[l].count - 1)
    }
    Keys.onPressed: (e) => {
        const cur = grid.browser.cursorRow(), n = grid.folder.count
        const plain = !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier | Qt.ControlModifier))
        let next = -1
        if (e.key === Qt.Key_Right && plain) next = cur < 0 ? 0 : Math.min(n - 1, cur + 1)
        else if (e.key === Qt.Key_Left && plain) next = Math.max(0, cur - 1)
        else if (e.key === Qt.Key_Down && plain) next = cur < 0 ? 0 : below(cur, 1)
        else if (e.key === Qt.Key_Up && plain) next = cur < 0 ? 0 : below(cur, -1)
        else if (e.key === Qt.Key_Home) next = 0
        else if (e.key === Qt.Key_End) next = n - 1
        else if (e.key === Qt.Key_PageDown || e.key === Qt.Key_PageUp) {
            next = Math.max(0, cur)
            for (let i = Math.max(1, Math.floor(grid.height / grid.cellHeight)); i > 0; --i) next = below(next, e.key === Qt.Key_PageDown ? 1 : -1)
        }
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { grid.browser.startRename(); e.accepted = true; return }
        else if (e.key === Qt.Key_Space && plain && typeSelect.typed === "") { grid.browser.quickLook(); e.accepted = true; return }
        else if (e.key === Qt.Key_Escape) { grid.browser.selectOnly(""); e.accepted = true; return }
        else { e.accepted = typeSelect.feed(e); return }
        if (next >= 0 && next < n) grid.browser.selectRow(next, e.modifiers & Qt.ShiftModifier)
        e.accepted = true
    }
}
