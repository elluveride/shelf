import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Icon view (ref 27-Golden-Gate-Finder-Get-Info.png: 64 pt icons on a 112 pt pitch, a grey rounded tile behind
// the selected icon, the name in an accent pill, 2 lines max). Click/Cmd/Shift select, rubber band, double-click
// opens, Enter renames, arrows move, type-to-select, drag and drop (folders are drop targets).
GridView {
    id: grid
    required property var browser
    focus: true
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: false
    readonly property real side: Tokens.finderGridSide
    readonly property int cols: Math.max(1, Math.floor((width - 2 * side) / Tokens.finderIconCellWidth))
    leftMargin: side; rightMargin: side
    topMargin: Tokens.finderGridTop; bottomMargin: Tokens.finderGridTop
    cellWidth: Math.floor((width - 2 * side) / cols)
    cellHeight: Tokens.finderIconCellHeight
    cacheBuffer: cellHeight * 2
    readonly property bool focused: activeFocus && browser.window.active
    C.ScrollBar.vertical: FinderScrollBar {}

    function revealRow(row) { positionViewAtIndex(row, GridView.Contain) }

    delegate: Item {
        id: cell
        required property int index
        required property string url
        required property string name
        required property string path
        required property string mime
        required property string appIcon
        required property string targetUrl
        required property bool isDir
        required property bool thumbable
        readonly property bool selected: grid.browser.selection[url] === true
        readonly property bool editing: grid.browser.renaming === url
        width: grid.cellWidth; height: grid.cellHeight

        Rectangle {   // icon tile behind the selected icon (and drop target highlight)
            id: tile
            visible: cell.selected || drop.containsDrag
            anchors.horizontalCenter: parent.horizontalCenter
            width: Tokens.finderIconTileWidth; height: Tokens.finderIconTileHeight
            radius: Tokens.finderIconTileRadius
            color: drop.containsDrag ? Tokens.finderDropTarget : Tokens.finderIconTile
        }
        FileIcon {
            id: icon
            anchors.centerIn: tile
            size: grid.browser.iconSize
            url: cell.url; name: cell.name; path: cell.path; mime: cell.mime; appIcon: cell.appIcon
            isDir: cell.isDir; thumbable: cell.thumbable
        }
        Rectangle {   // selection pill behind the name
            visible: cell.selected && !cell.editing
            x: label.x + (label.width - label.contentWidth) / 2 - Tokens.finderIconLabelPadding
            y: label.y - 1
            width: label.contentWidth + 2 * Tokens.finderIconLabelPadding
            height: label.contentHeight + 2
            radius: Tokens.finderLabelPillRadius
            color: grid.focused ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : Tokens.finderLabelInactive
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
        RenameField {
            visible: cell.editing
            active: cell.editing
            anchors.horizontalCenter: parent.horizontalCenter
            y: label.y - 2
            width: Tokens.finderIconLabelWidth + 8
            original: cell.name
            onCommitted: (text) => grid.browser.commitRename(cell.url, text)
            onCanceled: grid.browser.cancelRename()
        }

        Item {
            id: dragProxy
            Drag.active: ma.drag.active
            Drag.dragType: Drag.Automatic
            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
            Drag.proposedAction: Qt.MoveAction
            Drag.mimeData: ({ "text/uri-list": grid.browser.dragUris(cell.url) })
            Drag.imageSource: cell.isDir ? "image://appicon/folder" : "image://symbol/doc?c=%23808080"
        }
        MouseArea {
            id: ma
            x: (parent.width - Tokens.finderIconCellWidth) / 2
            width: Tokens.finderIconCellWidth; height: parent.height
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: true
            drag.target: grid.browser.scheme === "applications" || cell.editing ? null : dragProxy
            drag.threshold: 6
            onPressed: (m) => {
                grid.forceActiveFocus()
                if (!cell.selected || (m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier)))
                    grid.browser.select(cell.url, m.modifiers)
                if (m.button === Qt.RightButton)
                    grid.browser.showMenu(mapToItem(grid.browser, m.x, m.y).x, mapToItem(grid.browser, m.x, m.y).y, "item")
            }
            onReleased: dragProxy.x = dragProxy.y = 0
            onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) grid.browser.openEntry(grid.model.get(cell.index)) }
        }
        DropArea {
            id: drop
            anchors.fill: tile
            enabled: cell.isDir && !cell.selected
            keys: ["text/uri-list"]
            onDropped: (d) => grid.browser.dropOnto(d, cell.targetUrl || cell.url)
        }
    }

    // ---- background: deselect, rubber band, context menu, drop into this folder
    MouseArea {
        id: bg
        parent: grid
        anchors.fill: parent
        z: -1
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        property point start
        property var base: ({})
        onPressed: (m) => {
            grid.forceActiveFocus()
            if (!(m.modifiers & (Qt.ShiftModifier | Qt.MetaModifier | Qt.ControlModifier)))
                grid.browser.selectOnly("")
            base = grid.browser.selection
            start = Qt.point(m.x + grid.contentX, m.y + grid.contentY)
            band.visible = false
            if (m.button === Qt.RightButton)
                grid.browser.showMenu(m.x, m.y, "background")
        }
        onPositionChanged: (m) => {
            const p = Qt.point(m.x + grid.contentX, m.y + grid.contentY)
            const r = Qt.rect(Math.min(start.x, p.x), Math.min(start.y, p.y), Math.abs(p.x - start.x), Math.abs(p.y - start.y))
            band.x = r.x - grid.contentX; band.y = r.y - grid.contentY; band.width = r.width; band.height = r.height
            band.visible = r.width > 3 || r.height > 3
            const s = Object.assign({}, base)
            for (let i = 0; i < grid.count; ++i) {
                const cx = grid.leftMargin + (i % grid.cols) * grid.cellWidth + (grid.cellWidth - Tokens.finderIconTileWidth) / 2
                const cy = Math.floor(i / grid.cols) * grid.cellHeight + grid.originY + grid.topMargin
                if (cx < r.x + r.width && cx + Tokens.finderIconTileWidth > r.x && cy < r.y + r.height && cy + grid.cellHeight - 10 > r.y)
                    s[grid.model.get(i).url] = true
            }
            grid.browser.selection = s
        }
        onReleased: band.visible = false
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
        parent: grid
        anchors.fill: parent
        z: -2
        keys: ["text/uri-list"]
        onDropped: (d) => grid.browser.dropOnto(d, grid.browser.writable ? grid.browser.location : "")
    }
    EmptyState { parent: grid; browser: grid.browser; model: grid.model }

    // ---- keyboard
    TypeSelect { id: typeSelect; browser: grid.browser; model: grid.model }
    Keys.onPressed: (e) => {
        const cur = Math.max(-1, grid.model.indexOfUrl(grid.browser.anchorUrl))
        let next = -1
        if (e.key === Qt.Key_Right) next = cur + 1
        else if (e.key === Qt.Key_Left) next = Math.max(0, cur - 1)
        else if (e.key === Qt.Key_Down && !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier))) next = cur < 0 ? 0 : Math.min(grid.count - 1, cur + grid.cols)
        else if (e.key === Qt.Key_Up && !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier))) next = cur < 0 ? 0 : Math.max(0, cur - grid.cols)
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { grid.browser.startRename(); e.accepted = true; return }
        else if (e.key === Qt.Key_Escape) { grid.browser.selectOnly(""); e.accepted = true; return }
        else { e.accepted = typeSelect.feed(e); return }
        if (next >= 0 && next < grid.count) grid.browser.selectRow(next, e.modifiers & Qt.ShiftModifier)
        e.accepted = true
    }
}
