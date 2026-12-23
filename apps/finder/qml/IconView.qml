import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Icon view (ref 27-Golden-Gate-Finder-Get-Info.png: 64 pt icons on a 112 pt pitch, a grey rounded tile behind
// the selected icon, the name in an accent pill, 2 lines max). Click/Cmd/Shift select, rubber band (auto-scrolls
// past the edges), double-click opens, Enter renames, arrows/Home/End/Page keys move, Space previews,
// type-to-select, drag and drop (folders are drop targets).
// Delegates are pooled (reuseItems) and kept light: scrolling a 3,000-item folder used to create and destroy a
// full delegate (doc icon render target, rename field, ...) per cell entering the viewport.
GridView {
    id: grid
    required property var browser
    focus: true
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: false
    reuseItems: true
    readonly property real side: Tokens.finderGridSide
    readonly property int cols: Math.max(1, Math.floor((width - 2 * side) / Tokens.finderIconCellWidth))
    leftMargin: side; rightMargin: side
    topMargin: Tokens.finderGridTop; bottomMargin: Tokens.finderGridTop
    cellWidth: Math.floor((width - 2 * side) / cols)
    cellHeight: Tokens.finderIconCellHeight
    cacheBuffer: cellHeight * 2
    readonly property real dpr: Screen.devicePixelRatio
    readonly property bool focused: activeFocus && !!browser && browser.window.active
    readonly property color pillColor: focused ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : Tokens.finderLabelInactive
    C.ScrollBar.vertical: FinderScrollBar {}
    SmoothWheel { flick: grid }

    function revealRow(row) { positionViewAtIndex(row, GridView.Contain) }
    readonly property Flickable scroller: grid
    function iconItem(url) { const c = itemAtIndex(grid.model.indexOfUrl(url)); return c ? c.icon : null }

    delegate: Item {
        id: cell
        required property int index
        required property string url
        required property string name
        required property string path
        required property string mime
        required property string appIcon
        required property string iconName
        required property bool isLink
        required property string targetUrl
        required property bool isDir
        required property bool thumbable
        readonly property bool selected: grid.browser.selection[url] === true
        readonly property bool editing: grid.browser.renaming === url
        readonly property Item icon: cellIcon
        opacity: grid.browser.panel && !isDir && !grid.browser.allows(name, mime, false) ? Tokens.filePanelDimmedOpacity : 1   // Open/Save panel filters
        width: grid.cellWidth; height: grid.cellHeight
        GridView.onReused: { dragProxy.x = 0; dragProxy.y = 0 }

        Rectangle {   // icon tile behind the selected icon (and drop target highlight)
            id: tile
            visible: cell.selected || (drop.enabled && drop.containsDrag)
            anchors.horizontalCenter: parent.horizontalCenter
            width: Tokens.finderIconTileWidth; height: Tokens.finderIconTileHeight
            radius: Tokens.finderIconTileRadius
            color: drop.containsDrag ? Tokens.finderDropTarget : Tokens.finderIconTile
        }
        FileIcon {
            id: cellIcon
            anchors.centerIn: tile
            size: grid.browser.iconSize
            dpr: grid.dpr
            url: cell.url; name: cell.name; path: cell.path; mime: cell.mime; appIcon: cell.appIcon; iconName: cell.iconName; isLink: cell.isLink
            isDir: cell.isDir; thumbable: cell.thumbable
        }
        Rectangle {   // selection pill behind the name
            visible: cell.selected && !cell.editing
            x: label.x + (label.width - label.contentWidth) / 2 - Tokens.finderIconLabelPadding
            y: label.y - 1
            width: label.contentWidth + 2 * Tokens.finderIconLabelPadding
            height: label.contentHeight + 2
            radius: Tokens.finderLabelPillRadius
            color: grid.pillColor
        }
        Text {
            id: label
            visible: !cell.editing
            anchors.horizontalCenter: parent.horizontalCenter
            y: tile.height + Tokens.finderIconLabelGap
            width: Tokens.finderIconLabelWidth
            text: cell.name
            font: Tokens.finderLabelFont
            color: cell.selected && grid.focused ? "white" : Tokens.labelPrimary
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            maximumLineCount: 2
            elide: Text.ElideMiddle
        }
        Loader {   // the rename field only exists while renaming
            active: cell.editing
            anchors.horizontalCenter: parent.horizontalCenter
            y: label.y - 2
            width: Tokens.finderIconLabelWidth + 8
            sourceComponent: RenameField {
                active: true
                original: cell.name
                onCommitted: (text) => grid.browser.commitRename(cell.url, text)
                onCanceled: grid.browser.cancelRename()
            }
        }

        Item { id: dragProxy }   // the drag itself is browser.startDrag(): a folder springing open destroys this row
        MouseArea {
            id: ma
            x: (parent.width - Tokens.finderIconCellWidth) / 2
            width: Tokens.finderIconCellWidth; height: parent.height
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: true
            drag.target: grid.browser.scheme === "applications" || cell.editing ? null : dragProxy
            drag.threshold: 6
            visible: !grid.browser.dragging   // lets go of the press (enabled: false doesn't)
            drag.onActiveChanged: if (drag.active) grid.browser.startDrag(grid.browser.dragUris(cell.url), grid.browser.dragImage(cell.name, cell.isDir, cell.appIcon, cell.path, cell.mime))
            property bool collapse: false   // plain click on an already selected item: select just it on release
            onPressed: (m) => {
                grid.forceActiveFocus()
                const mods = m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier)
                collapse = cell.selected && !mods && m.button === Qt.LeftButton
                if (!cell.selected || mods)
                    grid.browser.select(cell.url, m.modifiers)
                else
                    grid.browser.cursorUrl = cell.url
                if (m.button === Qt.RightButton) {
                    const p = mapToItem(grid.browser, m.x, m.y)
                    grid.browser.showMenu(p.x, p.y, "item")
                }
            }
            onClicked: if (collapse && grid.browser.selectionCount > 1) grid.browser.selectOnly(cell.url)
            onReleased: { dragProxy.x = 0; dragProxy.y = 0 }
            onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) grid.browser.openEntry(grid.model.get(cell.index)) }
        }
        DropArea {
            id: drop
            anchors.fill: tile
            enabled: cell.isDir && !(cell.selected && grid.browser.dragging)   // not into itself
            keys: ["text/uri-list"]
            onContainsDragChanged: grid.browser.springOver(drop, cell.targetUrl || cell.url)
            onDropped: (d) => grid.browser.dropOnto(d, cell.targetUrl || cell.url)
        }
    }

    // ---- background: deselect, rubber band, context menu, drop into this folder.
    // Pointer delivery visits negative-z children *after* their parent, so at z -1 the GridView itself took every
    // press on empty space (no deselect, no rubber band, no background menu). The content is lifted above it instead.
    Component.onCompleted: contentItem.z = 1
    MouseArea {
        id: bg
        parent: grid
        anchors.fill: parent
        z: 0
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        property point start        // content coordinates
        property point last         // view coordinates of the pointer
        property var base: ({})
        property bool banding: false
        onPressed: (m) => {
            grid.forceActiveFocus()
            if (!(m.modifiers & (Qt.ShiftModifier | Qt.MetaModifier | Qt.ControlModifier)))
                grid.browser.selectOnly("")
            base = grid.browser.selection
            start = Qt.point(m.x + grid.contentX, m.y + grid.contentY)
            last = Qt.point(m.x, m.y)
            banding = m.button === Qt.LeftButton
            band.visible = false
            if (m.button === Qt.RightButton)
                grid.browser.showMenu(m.x, m.y, "background")
        }
        onPositionChanged: (m) => {
            if (!banding) return
            last = Qt.point(m.x, m.y)
            update()
        }
        onReleased: { banding = false; band.visible = false }
        onCanceled: { banding = false; band.visible = false }
        // only the cells under the band are visited (the old loop walked every item in the folder per move)
        function update() {
            const p = Qt.point(last.x + grid.contentX, last.y + grid.contentY)
            const r = Qt.rect(Math.min(start.x, p.x), Math.min(start.y, p.y), Math.abs(p.x - start.x), Math.abs(p.y - start.y))
            band.x = r.x - grid.contentX; band.y = r.y - grid.contentY; band.width = r.width; band.height = r.height
            band.visible = r.width > 3 || r.height > 3
            const s = Object.assign({}, base)
            // content coordinates: cells sit at originX/Y + col/row * cell size (margins only offset contentX/Y)
            const top = grid.originY
            const left = grid.originX
            const inset = (grid.cellWidth - Tokens.finderIconTileWidth) / 2
            const r0 = Math.max(0, Math.floor((r.y - top - grid.cellHeight + 10) / grid.cellHeight) + 1)
            const r1 = Math.floor((r.y + r.height - top) / grid.cellHeight)
            const c0 = Math.max(0, Math.floor((r.x - left - inset - Tokens.finderIconTileWidth) / grid.cellWidth) + 1)
            const c1 = Math.min(grid.cols - 1, Math.floor((r.x + r.width - left - inset) / grid.cellWidth))
            for (let row = r0; row <= r1; ++row) {
                for (let col = c0; col <= c1; ++col) {
                    const i = row * grid.cols + col
                    if (i >= grid.count) break
                    s[grid.model.urlAt(i)] = true
                }
            }
            grid.browser.selection = s
        }
        Timer {   // auto-scroll while the band is dragged past the top/bottom edge
            interval: 16
            repeat: true
            running: bg.banding && (bg.last.y < 0 || bg.last.y > grid.height)
            onTriggered: {
                const over = bg.last.y < 0 ? bg.last.y : bg.last.y - grid.height
                const maxY = Math.max(grid.originY - grid.topMargin, grid.contentHeight + grid.originY + grid.bottomMargin - grid.height)
                grid.contentY = Math.max(grid.originY - grid.topMargin, Math.min(maxY, grid.contentY + over / 2))
                bg.update()
            }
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
    EmptyState { parent: grid; browser: grid.browser; model: grid.model }

    // ---- keyboard
    TypeSelect { id: typeSelect; browser: grid.browser; model: grid.model }
    Keys.onPressed: (e) => {
        const cur = grid.browser.cursorRow()
        const shift = e.modifiers & Qt.ShiftModifier
        const plain = !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier | Qt.ControlModifier))
        const page = Math.max(1, Math.floor(grid.height / grid.cellHeight)) * grid.cols
        let next = -1
        if (e.key === Qt.Key_Right && plain) next = cur < 0 ? 0 : Math.min(grid.count - 1, cur + 1)
        else if (e.key === Qt.Key_Left && plain) next = cur < 0 ? 0 : Math.max(0, cur - 1)
        else if (e.key === Qt.Key_Down && plain) next = cur < 0 ? 0 : Math.min(grid.count - 1, cur + grid.cols)
        else if (e.key === Qt.Key_Up && plain) next = cur < 0 ? 0 : Math.max(0, cur - grid.cols)
        else if (e.key === Qt.Key_Home) next = 0
        else if (e.key === Qt.Key_End) next = grid.count - 1
        else if (e.key === Qt.Key_PageDown) next = Math.min(grid.count - 1, Math.max(0, cur) + page)
        else if (e.key === Qt.Key_PageUp) next = Math.max(0, cur - page)
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { grid.browser.startRename(); e.accepted = true; return }
        else if (e.key === Qt.Key_Space && plain && typeSelect.typed === "") { grid.browser.quickLook(); e.accepted = true; return }
        else if (e.key === Qt.Key_Escape) { grid.browser.selectOnly(""); e.accepted = true; return }
        else { e.accepted = typeSelect.feed(e); return }
        if (next >= 0 && next < grid.count) grid.browser.selectRow(next, shift)
        e.accepted = true
    }
}
