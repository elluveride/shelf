import QtQuick
import ShelfKit
import ShelfFinder

// One item of the icon view, on its own (IconView's grid) or under a heading (GroupedIcons). `view` has what is the same for
// all of them: dpr, focused, pillColor, model.
Item {
    id: cell
    required property Item view
    required property var browser
    property int row: -1
    required property var tags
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
    readonly property bool selected: cell.browser.selection[url] === true
    readonly property bool editing: cell.browser.renaming === url
    readonly property Item icon: cellIcon
    opacity: cell.browser.itemOpacity(url, name, mime, isDir)   // Open/Save panel filters
    readonly property real grown: browser.iconSize - Tokens.finderIconSize
    function resetDrag() { dragProxy.x = 0; dragProxy.y = 0 }

    Rectangle {   // icon tile behind the selected icon (and drop target highlight)
        id: tile
        visible: cell.selected || (drop.enabled && drop.containsDrag)
        anchors.horizontalCenter: parent.horizontalCenter
        width: Tokens.finderIconTileWidth + cell.grown; height: Tokens.finderIconTileHeight + cell.grown
        radius: Tokens.finderIconTileRadius
        color: drop.containsDrag ? Tokens.finderDropTarget : Tokens.finderIconTile
    }
    FileIcon {
        id: cellIcon
        anchors.centerIn: tile
        size: cell.browser.iconSize
        dpr: cell.view.dpr
        url: cell.url; name: cell.name; path: cell.path; mime: cell.mime; appIcon: cell.appIcon; iconName: cell.iconName; isLink: cell.isLink
        isDir: cell.isDir; thumbable: cell.thumbable
    }
    TagDots {
        visible: !cell.editing
        tags: cell.tags
        x: label.x + (label.width - label.contentWidth) / 2 - width - Tokens.finderIconLabelPadding - 1
        y: label.y + (label.contentHeight / Math.max(1, label.lineCount) - height) / 2
    }
    Rectangle {   // selection pill behind the name
        visible: cell.selected && !cell.editing
        x: label.x + (label.width - label.contentWidth) / 2 - Tokens.finderIconLabelPadding
        y: label.y - 1
        width: label.contentWidth + 2 * Tokens.finderIconLabelPadding
        height: label.contentHeight + 2
        radius: Tokens.finderLabelPillRadius
        color: cell.view.pillColor
    }
    FontMetrics { id: metrics; font: Tokens.finderLabelFont }
    // two lines; a longer name loses the middle of its second one, not the end that tells it apart, as on the desktop
    function twoLines(name) {
        const room = Tokens.finderIconLabelWidth - 1
        name = name.replace(/[\n\r\t]/g, " ")
        if (metrics.advanceWidth(name) <= room) return name
        let n = Math.max(1, metrics.elidedText(name, Qt.ElideRight, room).length - 1)
        while (n < name.length && metrics.advanceWidth(name.slice(0, n + 1)) <= room) ++n
        const space = name.lastIndexOf(" ", n), high = name.charCodeAt(n - 1)
        if (space > 0) n = space
        else if (high >= 0xd800 && high < 0xdc00 && n > 1) --n   // not through the middle of an emoji
        return name.slice(0, n) + "\n" + metrics.elidedText(name.slice(n).trim(), Qt.ElideMiddle, room)
    }
    Text {
        id: label
        visible: !cell.editing
        anchors { horizontalCenter: parent.horizontalCenter; horizontalCenterOffset: -0.6 }
        y: tile.height + Tokens.finderIconLabelGap
        width: Tokens.finderIconLabelWidth
        text: cell.twoLines(cell.name)
        textFormat: Text.PlainText
        font: Tokens.finderLabelFont
        color: cell.selected && cell.view.focused ? "white" : Tokens.labelPrimary
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        maximumLineCount: 2
        elide: Text.ElideRight
    }
    Loader {   // the rename field only exists while renaming
        active: cell.editing
        anchors.horizontalCenter: parent.horizontalCenter
        y: label.y - 2
        width: Tokens.finderIconLabelWidth + 8
        sourceComponent: RenameField {
            active: true
            original: cell.name
            onCommitted: (text) => cell.browser.commitRename(cell.url, text)
            onCanceled: cell.browser.cancelRename()
        }
    }

    Item { id: dragProxy }   // the drag itself is browser.startDrag(): a folder springing open destroys this row
    MouseArea {
        id: ma
        x: (parent.width - cell.browser.iconCellWidth) / 2
        width: cell.browser.iconCellWidth; height: parent.height
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        drag.target: cell.browser.scheme === "applications" || cell.editing ? null : dragProxy
        drag.threshold: 6
        visible: !cell.browser.dragging   // lets go of the press (enabled: false doesn't)
        drag.onActiveChanged: if (drag.active) cell.browser.startDrag(cell.browser.dragUris(cell.url), cell.browser.dragImage(cell.name, cell.isDir, cell.appIcon, cell.path, cell.mime), cell.url)
        property bool collapse: false   // plain click on an already selected item: select just it on release
        onPressed: (m) => {
            cell.view.forceActiveFocus()
            const mods = m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier)
            collapse = cell.selected && !mods && m.button === Qt.LeftButton
            if (!cell.selected || mods)
                cell.browser.select(cell.url, m.modifiers)
            else
                cell.browser.cursorUrl = cell.url
            if (m.button === Qt.RightButton) {
                const p = mapToItem(cell.browser, m.x, m.y)
                cell.browser.showMenu(p.x, p.y, "item")
            }
        }
        onClicked: if (collapse && cell.browser.selectionCount > 1) cell.browser.selectOnly(cell.url)
        onReleased: { dragProxy.x = 0; dragProxy.y = 0 }
        onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) cell.browser.openEntry(cell.view.model.get(cell.row)) }
    }
    DropArea {
        id: drop
        anchors.fill: tile
        enabled: cell.isDir && !(cell.selected && cell.browser.dragging)   // not into itself
        keys: ["text/uri-list"]
        onContainsDragChanged: cell.browser.springOver(drop, cell.targetUrl || cell.url)
        onDropped: (d) => cell.browser.dropOnto(d, cell.targetUrl || cell.url)
    }
}
