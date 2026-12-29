import QtQuick
import ShelfKit
import ShelfFinder

// List view: sortable columns (Name / Date Modified / Size / Kind; click a header to sort, again to reverse),
// disclosure chevrons that expand folders in place, alternating rows, full-width accent selection.
FocusScope {
    id: lv
    required property var browser
    required property var model
    readonly property bool focused: list.activeFocus && browser.window.active
    readonly property real nameWidth: Math.max(160, width - scroll.gutter - Tokens.finderListDateWidth - Tokens.finderListSizeWidth - Tokens.finderListKindWidth - 2 * Tokens.finderListInset)
    readonly property var columns: [
        { key: "name", title: "Name", x: Tokens.finderListInset, w: nameWidth },
        { key: "modified", title: "Date Modified", x: Tokens.finderListInset + nameWidth, w: Tokens.finderListDateWidth },
        { key: "size", title: "Size", x: Tokens.finderListInset + nameWidth + Tokens.finderListDateWidth, w: Tokens.finderListSizeWidth, right: true },
        { key: "kind", title: "Kind", x: Tokens.finderListInset + nameWidth + Tokens.finderListDateWidth + Tokens.finderListSizeWidth, w: Tokens.finderListKindWidth }
    ]
    function revealRow(row) { list.positionViewAtIndex(row, ListView.Contain) }
    readonly property Flickable scroller: list
    function iconItem(url) { const r = list.itemAtIndex(lv.model.indexOfUrl(url)); return r ? r.iconArt : null }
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
                        if (parent.sorted) lv.browser.setOption("sortAscending", !lv.browser.sortAscending)
                        else lv.browser.setSort(parent.modelData.key)
                    }
                }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.finderDivider }
    }

    ListView {
        id: list
        Scroller { id: scroll; of: list }
        y: header.height
        width: parent.width
        height: parent.height - y
        clip: true
        focus: true
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        model: lv.model
        reuseItems: true
        section.property: lv.browser.groupBy !== "" ? "group" : ""
        section.delegate: GroupHeader { required property string section; width: list.width; title: section }
        cacheBuffer: Tokens.finderListRowHeight * 20
        readonly property real dpr: Screen.devicePixelRatio
        delegate: Item {
            id: row
            required property int index
            required property string url
            required property string name
            required property string path
            required property string mime
            required property string appIcon
            required property string iconName
            required property bool isLink
            required property string targetUrl
            required property string modifiedText
            required property string sizeText
            required property string kind
            required property bool isDir
            required property bool thumbable
            required property bool expanded
            required property int depth
            required property var tags
            readonly property bool selected: lv.browser.selection[url] === true
            readonly property bool editing: lv.browser.renaming === url
            readonly property Item iconArt: icon
            opacity: lv.browser.itemOpacity(url, name, mime, isDir)
            readonly property color ink: selected && lv.focused ? "white" : Tokens.labelPrimary
            readonly property color ink2: selected && lv.focused ? "white" : Tokens.labelSecondary
            property bool animateChevron: false
            width: list.width - scroll.gutter; height: Tokens.finderListRowHeight
            ListView.onReused: { animateChevron = false; dragProxy.x = 0; dragProxy.y = 0 }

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
                Behavior on rotation { enabled: row.animateChevron; MotionAnimation { role: "control"; curve: "easeOut" } }
                TapHandler { onTapped: { row.animateChevron = true; lv.model.toggleExpanded(row.index) } }
            }
            FileIcon {
                id: icon
                x: row.nameX + 14; anchors.verticalCenter: parent.verticalCenter
                size: Tokens.finderListIcon
                dpr: list.dpr
                url: row.url; name: row.name; path: row.path; mime: row.mime; appIcon: row.appIcon; iconName: row.iconName; isLink: row.isLink
                isDir: row.isDir; thumbable: row.thumbable
            }
            TagDots {
                visible: !row.editing && shown.length > 0
                tags: row.tags
                x: lv.nameWidth + Tokens.finderListInset - width - 8
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: !row.editing
                x: icon.x + icon.width + 6
                width: lv.nameWidth + Tokens.finderListInset - x - 8 - (row.tags.length ? Tokens.finderTagDotSmall * 2 + 6 : 0)
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignLeft   // an Arabic or Hebrew name stays beside its icon
                text: row.name; font: Tokens.bodyFont; color: row.ink
                elide: Text.ElideMiddle
            }
            Loader {
                active: row.editing
                x: icon.x + icon.width + 4
                width: lv.nameWidth + Tokens.finderListInset - x - 8
                anchors.verticalCenter: parent.verticalCenter
                sourceComponent: RenameField {
                    active: true
                    font: Tokens.bodyFont
                    alignment: TextInput.AlignLeft
                    original: row.name
                    onCommitted: (text) => lv.browser.commitRename(row.url, text)
                    onCanceled: lv.browser.cancelRename()
                }
            }
            Text {
                x: lv.columns[1].x + 8; width: lv.columns[1].w - 16
                anchors.verticalCenter: parent.verticalCenter
                text: row.modifiedText; font: Tokens.bodyFont; color: row.ink2; elide: Text.ElideRight
            }
            Text {
                x: lv.columns[2].x + 8; width: lv.columns[2].w - 16
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignRight
                text: row.sizeText; font: Tokens.bodyFont; color: row.ink2; elide: Text.ElideRight
            }
            Text {
                x: lv.columns[3].x + 8; width: lv.columns[3].w - 16
                anchors.verticalCenter: parent.verticalCenter
                text: row.kind; font: Tokens.bodyFont; color: row.ink2; elide: Text.ElideRight
            }
            Item { id: dragProxy }   // the drag itself is browser.startDrag(): a folder springing open destroys this row
            MouseArea {
                id: ma
                anchors.fill: parent
                z: -1
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                preventStealing: true
                drag.target: lv.browser.scheme === "applications" || row.editing ? null : dragProxy
                drag.threshold: 6
                visible: !lv.browser.dragging   // lets go of the press (enabled: false doesn't)
                drag.onActiveChanged: if (drag.active) lv.browser.startDrag(lv.browser.dragUris(row.url), lv.browser.dragImage(row.name, row.isDir, row.appIcon, row.path, row.mime))
                property bool collapse: false
                onPressed: (m) => {
                    list.forceActiveFocus()
                    const mods = m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier)
                    collapse = row.selected && !mods && m.button === Qt.LeftButton
                    if (!row.selected || mods)
                        lv.browser.select(row.url, m.modifiers)
                    else
                        lv.browser.cursorUrl = row.url
                    if (m.button === Qt.RightButton) {
                        const p = mapToItem(lv.browser, m.x, m.y)
                        lv.browser.showMenu(p.x, p.y, "item")
                    }
                }
                onClicked: if (collapse && lv.browser.selectionCount > 1) lv.browser.selectOnly(row.url)
                onReleased: { dragProxy.x = 0; dragProxy.y = 0 }
                onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) lv.browser.openEntry(lv.model.get(row.index)) }
            }
            DropArea {
                id: drop
                anchors.fill: parent
                enabled: row.isDir && !(row.selected && lv.browser.dragging)
                keys: ["text/uri-list"]
                onContainsDragChanged: lv.browser.springOver(drop, row.targetUrl || row.url)
                onDropped: (d) => lv.browser.dropOnto(d, row.targetUrl || row.url)
            }
        }
        Component.onCompleted: contentItem.z = 1   // background MouseArea below the rows but above the ListView (see IconView)
        MouseArea {
            parent: list
            anchors.fill: parent
            z: 0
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
            id: listDrop
            parent: list
            anchors.fill: parent
            z: -2
            keys: ["text/uri-list"]
            onContainsDragChanged: lv.browser.springOver(listDrop, "")
            onDropped: (d) => lv.browser.dropOnto(d, lv.browser.writable ? lv.browser.location : "")
        }
        EmptyState { parent: list; browser: lv.browser; model: lv.model }
        TypeSelect { id: typeSelect; browser: lv.browser; model: lv.model }
        Keys.onPressed: (e) => {
            const m = lv.model
            const cur = lv.browser.cursorRow()
            const shift = e.modifiers & Qt.ShiftModifier
            const plain = !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier | Qt.ControlModifier))
            const page = Math.max(1, Math.floor(list.height / Tokens.finderListRowHeight) - 1)
            if (e.key === Qt.Key_Down && plain) lv.browser.selectRow(cur < 0 ? 0 : Math.min(m.count - 1, cur + 1), shift)
            else if (e.key === Qt.Key_Up && plain) lv.browser.selectRow(cur < 0 ? 0 : Math.max(0, cur - 1), shift)
            else if (e.key === Qt.Key_Home) lv.browser.selectRow(0, shift)
            else if (e.key === Qt.Key_End) lv.browser.selectRow(m.count - 1, shift)
            else if (e.key === Qt.Key_PageDown) lv.browser.selectRow(Math.min(m.count - 1, Math.max(0, cur) + page), shift)
            else if (e.key === Qt.Key_PageUp) lv.browser.selectRow(Math.max(0, cur - page), shift)
            else if (e.key === Qt.Key_Right && cur >= 0) {
                const en = m.get(cur)
                if (en.isDir && !en.expanded) m.toggleExpanded(cur)
            } else if (e.key === Qt.Key_Left && cur >= 0) {
                const en = m.get(cur)
                if (en.expanded) m.toggleExpanded(cur)
                else if (en.depth > 0) {   // Finder: Left on a child selects its enclosing folder
                    let p = cur - 1
                    while (p >= 0 && m.get(p).depth >= en.depth) --p
                    if (p >= 0) lv.browser.selectRow(p, 0)
                }
            }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) lv.browser.startRename()
            else if (e.key === Qt.Key_Space && plain && typeSelect.typed === "") lv.browser.quickLook()
            else if (e.key === Qt.Key_Escape) lv.browser.selectOnly("")
            else { e.accepted = typeSelect.feed(e); return }
            e.accepted = true
        }
    }
}
