import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// List view: sortable columns (Name / Date Modified / Size / Kind; click a header to sort, again to reverse),
// disclosure chevrons that expand folders in place, alternating rows, full-width accent selection.
FocusScope {
    id: lv
    required property var browser
    required property var model
    readonly property bool focused: list.activeFocus && browser.window.active
    readonly property real nameWidth: Math.max(160, width - Tokens.finderListDateWidth - Tokens.finderListSizeWidth - Tokens.finderListKindWidth - 2 * Tokens.finderListInset)
    readonly property var columns: [
        { key: "name", title: "Name", x: Tokens.finderListInset, w: nameWidth },
        { key: "modified", title: "Date Modified", x: Tokens.finderListInset + nameWidth, w: Tokens.finderListDateWidth },
        { key: "size", title: "Size", x: Tokens.finderListInset + nameWidth + Tokens.finderListDateWidth, w: Tokens.finderListSizeWidth, right: true },
        { key: "kind", title: "Kind", x: Tokens.finderListInset + nameWidth + Tokens.finderListDateWidth + Tokens.finderListSizeWidth, w: Tokens.finderListKindWidth }
    ]
    function revealRow(row) { list.positionViewAtIndex(row, ListView.Contain) }
    onActiveFocusChanged: if (activeFocus) list.forceActiveFocus()

    // header
    Item {
        id: header
        width: parent.width; height: Tokens.finderListHeaderHeight
        Repeater {
            model: lv.columns
            Item {
                required property var modelData
                required property int index
                readonly property bool sorted: lv.model.sortRole === modelData.key
                x: modelData.x; width: modelData.w; height: header.height
                Rectangle {
                    visible: index > 0
                    x: 0; anchors.verticalCenter: parent.verticalCenter
                    width: 1; height: parent.height - 12
                    color: Tokens.finderDivider
                }
                Text {
                    x: 8; width: parent.width - 30
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: parent.modelData.right ? Text.AlignRight : Text.AlignLeft
                    text: parent.modelData.title
                    font: parent.sorted ? Tokens.subheadlineStyleEmphasizedFont : Tokens.subheadlineStyleFont
                    color: Tokens.labelSecondary
                    elide: Text.ElideRight
                }
                SFSymbol {
                    visible: parent.sorted
                    anchors.right: parent.right; anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron.down"; pointSize: 8
                    color: Tokens.labelSecondary
                    rotation: lv.model.sortAscending ? 180 : 0
                }
                TapHandler {
                    onTapped: {
                        if (parent.sorted) lv.model.sortAscending = !lv.model.sortAscending
                        else { lv.model.sortRole = parent.modelData.key; lv.model.sortAscending = parent.modelData.key === "name" || parent.modelData.key === "kind" }
                    }
                }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.finderDivider }
    }

    ListView {
        id: list
        y: header.height
        width: parent.width
        height: parent.height - y
        clip: true
        focus: true
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        model: lv.model
        cacheBuffer: Tokens.finderListRowHeight * 20
        C.ScrollBar.vertical: FinderScrollBar {}
        delegate: Item {
            id: row
            required property int index
            required property string url
            required property string name
            required property string path
            required property string mime
            required property string appIcon
            required property string targetUrl
            required property string modifiedText
            required property string sizeText
            required property string kind
            required property bool isDir
            required property bool thumbable
            required property bool expanded
            required property int depth
            readonly property bool selected: lv.browser.selection[url] === true
            readonly property bool editing: lv.browser.renaming === url
            readonly property color ink: selected && lv.focused ? "white" : Tokens.labelPrimary
            readonly property color ink2: selected && lv.focused ? "white" : Tokens.labelSecondary
            width: list.width; height: Tokens.finderListRowHeight

            Rectangle {
                visible: index % 2 === 1 && !row.selected
                x: Tokens.finderListInset; width: parent.width - 2 * x; height: parent.height
                radius: Tokens.finderListRowRadius
                color: Tokens.finderRowAlternate
            }
            Rectangle {
                visible: row.selected || drop.containsDrag
                x: Tokens.finderListInset; width: parent.width - 2 * x; height: parent.height
                radius: Tokens.finderListRowRadius
                color: drop.containsDrag ? Tokens.finderDropTarget
                     : lv.focused ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : Tokens.finderSelectionInactive
            }
            readonly property real nameX: Tokens.finderListInset + 6 + row.depth * Tokens.finderListIndent
            SFSymbol {
                visible: row.isDir && lv.browser.scheme !== "applications"
                x: row.nameX; anchors.verticalCenter: parent.verticalCenter
                name: "chevron.right"; pointSize: 8
                color: row.ink2
                rotation: row.expanded ? 90 : 0
                Behavior on rotation { NumberAnimation { duration: 120 } }
                TapHandler { onTapped: lv.model.toggleExpanded(row.index) }
            }
            FileIcon {
                id: icon
                x: row.nameX + 14; anchors.verticalCenter: parent.verticalCenter
                size: Tokens.finderListIcon
                url: row.url; name: row.name; path: row.path; mime: row.mime; appIcon: row.appIcon
                isDir: row.isDir; thumbable: row.thumbable
            }
            Text {
                visible: !row.editing
                x: icon.x + icon.width + 6
                width: lv.nameWidth + Tokens.finderListInset - x - 8
                anchors.verticalCenter: parent.verticalCenter
                text: row.name; font: Tokens.bodyFont; color: row.ink
                elide: Text.ElideMiddle
            }
            RenameField {
                visible: row.editing
                active: row.editing
                x: icon.x + icon.width + 4
                width: lv.nameWidth + Tokens.finderListInset - x - 8
                anchors.verticalCenter: parent.verticalCenter
                font: Tokens.bodyFont
                alignment: TextInput.AlignLeft
                original: row.name
                onCommitted: (text) => lv.browser.commitRename(row.url, text)
                onCanceled: lv.browser.cancelRename()
            }
            Text {
                x: lv.columns[1].x + 8; width: lv.columns[1].w - 16
                anchors.verticalCenter: parent.verticalCenter
                text: row.modifiedText; font: Tokens.bodyFont; color: row.ink2; elide: Text.ElideRight
            }
            Text {
                x: lv.columns[2].x + 8; width: lv.columns[2].w - 30
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignRight
                text: row.sizeText; font: Tokens.bodyFont; color: row.ink2; elide: Text.ElideRight
            }
            Text {
                x: lv.columns[3].x + 8; width: lv.columns[3].w - 16
                anchors.verticalCenter: parent.verticalCenter
                text: row.kind; font: Tokens.bodyFont; color: row.ink2; elide: Text.ElideRight
            }
            Item {
                id: dragProxy
                Drag.active: ma.drag.active
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                Drag.proposedAction: Qt.MoveAction
                Drag.mimeData: ({ "text/uri-list": lv.browser.dragUris(row.url) })
                Drag.imageSource: row.isDir ? "image://appicon/folder" : "image://symbol/doc?c=%23808080"
            }
            MouseArea {
                id: ma
                anchors.fill: parent
                z: -1
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                preventStealing: true
                drag.target: lv.browser.scheme === "applications" || row.editing ? null : dragProxy
                drag.threshold: 6
                onPressed: (m) => {
                    list.forceActiveFocus()
                    if (!row.selected || (m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier)))
                        lv.browser.select(row.url, m.modifiers)
                    if (m.button === Qt.RightButton) {
                        const p = mapToItem(lv.browser, m.x, m.y)
                        lv.browser.showMenu(p.x, p.y, "item")
                    }
                }
                onReleased: dragProxy.x = dragProxy.y = 0
                onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) lv.browser.openEntry(lv.model.get(row.index)) }
            }
            DropArea {
                id: drop
                anchors.fill: parent
                enabled: row.isDir && !row.selected
                keys: ["text/uri-list"]
                onDropped: (d) => lv.browser.dropOnto(d, row.targetUrl || row.url)
            }
        }
        MouseArea {
            parent: list
            anchors.fill: parent
            z: -1
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: (m) => {
                list.forceActiveFocus()
                lv.browser.selectOnly("")
                if (m.button === Qt.RightButton) {
                    const p = mapToItem(lv.browser, m.x, m.y)
                    lv.browser.showMenu(p.x, p.y, "background")
                }
            }
        }
        DropArea {
            parent: list
            anchors.fill: parent
            z: -2
            keys: ["text/uri-list"]
            onDropped: (d) => lv.browser.dropOnto(d, lv.browser.writable ? lv.browser.location : "")
        }
        EmptyState { parent: list; browser: lv.browser; model: lv.model }
        TypeSelect { id: typeSelect; browser: lv.browser; model: lv.model }
        Keys.onPressed: (e) => {
            const cur = lv.model.indexOfUrl(lv.browser.anchorUrl)
            if (e.key === Qt.Key_Down && !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier))) lv.browser.selectRow(Math.min(lv.model.count - 1, cur + 1), e.modifiers & Qt.ShiftModifier)
            else if (e.key === Qt.Key_Up && !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier))) lv.browser.selectRow(Math.max(0, cur - 1), e.modifiers & Qt.ShiftModifier)
            else if (e.key === Qt.Key_Right && cur >= 0) { if (lv.model.get(cur).isDir && !lv.model.get(cur).expanded) lv.model.toggleExpanded(cur) }
            else if (e.key === Qt.Key_Left && cur >= 0) { if (lv.model.get(cur).expanded) lv.model.toggleExpanded(cur) }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) lv.browser.startRename()
            else if (e.key === Qt.Key_Escape) lv.browser.selectOnly("")
            else { e.accepted = typeSelect.feed(e); return }
            e.accepted = true
        }
    }
}
