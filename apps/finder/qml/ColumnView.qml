import QtQuick
import ShelfKit
import ShelfFinder

// Column view (Miller columns, ref 27-Golden-Gate-Finder-Network.png: 244 pt columns split by hairlines, 22 pt
// rows, accent pill inset 10 pt, chevrons on folders) plus a preview column for a selected file. The columns are
// the path from browser.columnRoot to browser.location; columns that stay on screen keep their models (only the
// changed tail is rebuilt), so a 10,000-entry column isn't relisted when you drill into a sibling.
FocusScope {
    id: cv
    required property var browser
    property int activeColumn: 0
    property var activeModel: null
    readonly property bool focused: activeFocus && browser.window.active
    readonly property var selectedEntry: {
        const urls = Object.keys(browser.selection)
        if (urls.length !== 1 || activeColumn !== cols.count - 1 || !activeModel || activeModel.count < 0) return null   // count: re-run on changes
        const r = activeModel.indexOfUrl(urls[0])
        return r >= 0 ? activeModel.get(r) : null
    }
    readonly property bool showPreview: !!previewed && !previewed.isDir
    // What the preview column shows. It waits while an arrow key is held down: a preview for every file on the way is several times the
    // work of a frame
    property var previewed: null
    onSelectedEntryChanged: if (!hurrying) previewed = selectedEntry
    property bool hurrying: false
    onHurryingChanged: if (!hurrying) previewed = selectedEntry

    readonly property var path: chain(browser.columnRoot, browser.location)
    function chain(columnRoot, location) {
        const root = (columnRoot === undefined ? browser.columnRoot : columnRoot) || (location === undefined ? browser.location : location)
        const loc = location === undefined ? browser.location : location
        const out = [root]
        if (loc === root || !loc.startsWith(root)) return out
        const rest = loc.slice(root.length).replace(/^\/+/, "").split("/").filter(s => s !== "")
        let cur = root
        for (const part of rest) {
            cur = cur.endsWith("/") ? cur + part : cur + "/" + part
            out.push(cur)
        }
        return out
    }
    function sync() {
        const want = chain()
        let keep = 0
        while (keep < cols.count && keep < want.length && cols.get(keep).url === want[keep]) ++keep
        if (cols.count > keep) cols.remove(keep, cols.count - keep)
        for (let i = keep; i < want.length; ++i) cols.append({ url: want[i] })
        activeColumn = Math.min(activeColumn, cols.count - 1)
        if (activeColumn < cols.count - 1 && Object.keys(browser.selection).length === 0) activeColumn = cols.count - 1
        updateActiveModel()
        Qt.callLater(scrollToEnd)
    }
    // A new column scrolls into view instead of jumping there (macOS column view); the first layout is instant.
    property bool scrolled: false
    MotionAnimation { id: stripScroll; target: strip; property: "contentX"; role: "control"; curve: "easeInOut" }
    function scrollToEnd() {
        strip.forceLayout()
        const end = strip.originX + Math.max(0, strip.contentWidth - strip.width)
        if (!scrolled || Tokens.reduceMotion || !strip.visible) {
            stripScroll.stop()
            strip.positionViewAtEnd()
            scrolled = true
            return
        }
        if (Math.abs(end - strip.contentX) < 1) return
        stripScroll.to = end
        stripScroll.restart()
    }
    function columnModel(i) {
        const it = strip.itemAtIndex(i)
        return it ? it.folderModel : null
    }
    function updateActiveModel() {
        const m = columnModel(activeColumn)
        if (m && m !== activeModel) activeModel = m
    }
    function iconItem(url) {
        const it = strip.itemAtIndex(activeColumn)
        return it ? it.iconItem(url) : null
    }
    function revealRow(row) {
        const it = strip.itemAtIndex(activeColumn)
        if (it) it.reveal(row)
    }
    Connections {
        target: cv.browser
        function onLocationChanged() { cv.activeColumn = cols.count; cv.sync() }
        function onColumnRootChanged() { cv.sync() }
    }
    Component.onCompleted: { activeColumn = 999; sync() }
    onActiveColumnChanged: updateActiveModel()

    ListModel { id: cols }

    ListView {
        id: strip
        Scroller { of: strip }
        anchors.fill: parent
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: cols
        interactive: contentWidth > width
        footer: Item {   // the preview column
            width: cv.showPreview ? Tokens.finderPreviewWidth : 0
            height: strip.height
            Loader {
                anchors.fill: parent
                active: cv.showPreview
                sourceComponent: PreviewPane { entry: cv.previewed }
            }
        }
        delegate: Item {
            id: column
            required property int index
            required property string url
            property var folderModel: fm
            readonly property bool isLast: index === cols.count - 1
            // from the browser's location, not cols.get(): ListModel.get() bindings don't re-run when the tail of the
            // model is replaced, so the folder leading to the next column lost its grey "on path" highlight
            readonly property string nextUrl: index + 1 < cv.path.length ? cv.path[index + 1] : ""
            width: Tokens.finderColumnWidth + 1
            height: strip.height
            function reveal(row) { rows.positionViewAtIndex(row, ListView.Contain) }
            function iconItem(url) { const r = rows.itemAtIndex(fm.indexOfUrl(url)); return r ? r.iconArt : null }

            FolderModel {
                id: fm
                url: column.url
                showHidden: FinderConfig.showHidden
                sortRole: cv.browser.sortRole; sortAscending: cv.browser.sortAscending; groupBy: cv.browser.groupBy
                onCompleted: { if (column.index === cv.activeColumn) cv.updateActiveModel(); cv.browser.applyPending() }
            }
            Component.onCompleted: cv.updateActiveModel()
            Item {
                width: Tokens.finderColumnWidth; height: parent.height
                EmptyState { browser: cv.browser; model: fm }
            }
            Rectangle { x: Tokens.finderColumnWidth; width: 1; height: parent.height; color: Tokens.finderDivider }
            ListView {
                id: rows
                Scroller { id: scroll; of: rows }
                width: Tokens.finderColumnWidth; height: parent.height
                topMargin: 4; bottomMargin: 4
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: fm
                reuseItems: true
                section.property: cv.browser.groupBy !== "" ? "group" : ""
                section.delegate: GroupHeader { required property string section; width: rows.width; title: section }
                property string nextUrl: column.nextUrl
                cacheBuffer: Tokens.finderColumnRowHeight * 20
                readonly property real dpr: Screen.devicePixelRatio
                delegate: Item {
                    id: r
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
                    required property var tags
                    // the folder leading to the next column keeps a grey pill. (This used to be a property named
                    // `onPath`, which QML parses as a signal handler name, so it never updated.)
                    readonly property string next: ListView.view ? ListView.view.nextUrl : ""
                    readonly property bool inPath: next !== "" && (url === next || targetUrl === next)
                    readonly property bool selected: (column.index === cv.activeColumn && cv.browser.selection[url] === true) || inPath
                    readonly property bool strong: selected && cv.focused && (column.index === cv.activeColumn || (inPath && column.index === cv.activeColumn - 1 && Object.keys(cv.browser.selection).length === 0))
                    readonly property bool editing: cv.browser.renaming === url
                    readonly property Item iconArt: ic
                    opacity: cv.browser.itemOpacity(url, name, mime, isDir)
                    width: rows.width - scroll.gutter; height: Tokens.finderColumnRowHeight
                    Rectangle {
                        id: hl
                        visible: r.selected || drop.containsDrag
                        x: Tokens.finderColumnRowInset; width: parent.width - 2 * x; height: parent.height
                        radius: Tokens.finderColumnRowRadius
                        color: drop.containsDrag ? Tokens.finderDropTarget
                             : r.strong ? (Tokens.accentName === "blue" ? Tokens.finderSelection : Tokens.accent) : Tokens.finderSelectionInactive
                    }
                    FileIcon {
                        id: ic
                        x: Tokens.finderColumnRowInset + 6; anchors.verticalCenter: parent.verticalCenter
                        size: Tokens.finderColumnIcon
                        dpr: rows.dpr
                        url: r.url; name: r.name; path: r.path; mime: r.mime; appIcon: r.appIcon; iconName: r.iconName; isLink: r.isLink
                        isDir: r.isDir; thumbable: r.thumbable
                    }
                    Text {
                        visible: !r.editing
                        x: ic.x + ic.width + 6
                        width: parent.width - x - Tokens.finderColumnRowInset - 18 - (r.tags.length ? Tokens.finderTagDotSmall * 2 + 4 : 0)
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignLeft
                        text: r.name; font: Tokens.bodyFont
                        color: r.strong ? "white" : Tokens.labelPrimary
                        elide: Text.ElideMiddle
                    }
                    Loader {
                        active: r.editing
                        x: ic.x + ic.width + 4
                        width: parent.width - x - Tokens.finderColumnRowInset - 14
                        anchors.verticalCenter: parent.verticalCenter
                        sourceComponent: RenameField {
                            active: true
                            font: Tokens.bodyFont
                            alignment: TextInput.AlignLeft
                            original: r.name
                            onCommitted: (text) => cv.browser.commitRename(r.url, text)
                            onCanceled: cv.browser.cancelRename()
                        }
                    }
                    Loader {
                        active: !r.editing && r.tags.length > 0
                        sourceComponent: TagDots { tags: r.tags }
                        anchors.right: parent.right; anchors.rightMargin: Tokens.finderColumnRowInset + 18
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    SFSymbol {
                        visible: r.isDir
                        anchors.right: parent.right; anchors.rightMargin: Tokens.finderColumnRowInset + 6
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron.right"; pointSize: 8
                        color: r.strong ? "white" : Tokens.labelSecondary
                    }
                    Item { id: dragProxy }   // the drag itself is browser.startDrag(): a folder springing open destroys this row
                    MouseArea {
                        id: ma
                        anchors.fill: parent
                        z: -1
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        preventStealing: true
                        drag.target: cv.browser.scheme === "applications" || r.editing ? null : dragProxy
                        drag.threshold: 6
                        visible: !cv.browser.dragging   // lets go of the press (enabled: false doesn't)
                        drag.onActiveChanged: if (drag.active) cv.browser.startDrag(cv.browser.dragUris(r.url), cv.browser.dragImage(r.name, r.isDir, r.appIcon, r.path, r.mime))
                        property bool collapse: false   // one of several selected items: all of them can be dragged from it
                        onPressed: (m) => {
                            collapse = column.index === cv.activeColumn && cv.browser.selectionCount > 1 && cv.browser.isSelected(r.url)
                                       && !(m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier))
                            if (!collapse) cv.clickRow(column.index, column.url, r.url, r.isDir, m)
                            else if (m.button === Qt.RightButton) { const p = mapToItem(cv.browser, m.x, m.y); cv.browser.showMenu(p.x, p.y, "item") }
                        }
                        onClicked: (m) => { if (collapse && m.button === Qt.LeftButton) cv.clickRow(column.index, column.url, r.url, r.isDir, m) }
                        onReleased: dragProxy.x = dragProxy.y = 0
                        onDoubleClicked: (m) => { if (!r.isDir && m.button === Qt.LeftButton) cv.browser.openEntry(fm.get(r.index)) }
                    }
                    DropArea {
                        id: drop
                        anchors.fill: parent
                        enabled: r.isDir
                        keys: ["text/uri-list"]
                        onContainsDragChanged: cv.browser.springOver(drop, r.targetUrl || r.url)
                        onDropped: (d) => cv.browser.dropOnto(d, r.targetUrl || r.url)
                    }
                }
                Component.onCompleted: contentItem.z = 1   // background MouseArea below the rows, above the ListView
                MouseArea {
                    parent: rows
                    anchors.fill: parent
                    z: 0
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (m) => {
                        cv.forceActiveFocus()
                        if (!column.isLast) cv.browser.go(column.url, "", true)
                        cv.activeColumn = column.index
                        cv.browser.selectOnly("")
                        if (m.button === Qt.RightButton) {
                            const p = mapToItem(cv.browser, m.x, m.y)
                            cv.browser.showMenu(p.x, p.y, "background")
                        }
                    }
                }
                DropArea {
                    id: columnDrop
                    parent: rows
                    anchors.fill: parent
                    z: -2
                    keys: ["text/uri-list"]
                    onContainsDragChanged: cv.browser.springOver(columnDrop, "")
                    onDropped: (d) => cv.browser.dropOnto(d, column.url.startsWith("file:") ? column.url : "")
                }
            }
        }
    }

    // An arrow key held down only selects; the folder it stops at opens beside it. Opening each one on the way took several times
    // as long as the key's repeat.
    property string passing: ""
    Timer { id: rest; interval: 120; onTriggered: cv.settle() }
    function settle() {
        rest.stop()
        const url = passing
        passing = ""
        hurrying = false
        if (url === "" || !activeModel || activeColumn >= cols.count || browser.selectionCount !== 1 || !browser.isSelected(url)) return
        const row = activeModel.indexOfUrl(url)
        if (row >= 0 && activeModel.isDirAt(row)) clickRow(activeColumn, cols.get(activeColumn).url, url, true, { modifiers: 0, button: Qt.LeftButton })
    }
    function clickRow(colIndex, colUrl, url, isDir, m) {
        passing = ""
        cv.forceActiveFocus()
        const mods = m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.MetaModifier)
        if (isDir && !mods) {
            browser.go(url, "", true)       // opens the folder in the next column
            activeColumn = colIndex
            updateActiveModel()
            browser.selectOnly(url)
        } else {
            if (colIndex !== cols.count - 1) browser.go(colUrl, "", true)   // drop the columns to the right
            activeColumn = colIndex
            updateActiveModel()
            browser.select(url, mods)
        }
        if (m.button === Qt.RightButton) {
            const p = mapToItem(browser, m.x, m.y)
            browser.showMenu(p.x, p.y, "item")
        }
    }

    TypeSelect { id: typeSelect; browser: cv.browser; model: cv.activeModel }
    function keySelect(row, repeats) {
        const m = cv.activeModel
        if (!m || row < 0 || row >= m.count) return
        const url = m.urlAt(row), dir = m.isDirAt(row)
        if (repeats) { hurrying = true; rest.restart() }
        clickRow(activeColumn, cols.get(activeColumn).url, url, dir && !repeats, { modifiers: 0, button: Qt.LeftButton })
        if (dir && repeats) passing = url
        revealRow(row)
    }
    Keys.onPressed: (e) => {
        const m = cv.activeModel
        if (!m) return
        if (hurrying && !e.isAutoRepeat) settle()
        const cur = browser.cursorRow()
        const plain = !(e.modifiers & (Qt.MetaModifier | Qt.AltModifier | Qt.ControlModifier))
        const page = Math.max(1, Math.floor(cv.height / Tokens.finderColumnRowHeight) - 1)
        if ((e.key === Qt.Key_Down || e.key === Qt.Key_Up) && plain) {
            const next = cur < 0 ? 0 : e.key === Qt.Key_Down ? Math.min(m.count - 1, cur + 1) : Math.max(0, cur - 1)
            if (next < 0) return
            if (e.modifiers & Qt.ShiftModifier) {   // extend within the column, don't open folders
                browser.selectRow(next, Qt.ShiftModifier)
            } else {
                keySelect(next, e.isAutoRepeat)
            }
        } else if (e.key === Qt.Key_Home) {
            keySelect(0)
        } else if (e.key === Qt.Key_End) {
            keySelect(m.count - 1)
        } else if (e.key === Qt.Key_PageDown) {
            keySelect(Math.min(m.count - 1, Math.max(0, cur) + page), e.isAutoRepeat)
        } else if (e.key === Qt.Key_PageUp) {
            keySelect(Math.max(0, cur - page), e.isAutoRepeat)
        } else if (e.key === Qt.Key_Right) {
            if (activeColumn + 1 < cols.count) {
                const nm = columnModel(activeColumn + 1)
                if (nm && nm.count > 0)
                    clickRow(activeColumn + 1, cols.get(activeColumn + 1).url, nm.urlAt(0), nm.isDirAt(0), { modifiers: 0, button: Qt.LeftButton })
            }
        } else if (e.key === Qt.Key_Left) {
            if (activeColumn > 0) {
                const parentUrl = cols.get(activeColumn).url
                browser.go(cols.get(activeColumn - 1).url, "", true)
                activeColumn = activeColumn - 1
                updateActiveModel()
                browser.selectOnly(parentUrl)
            }
        } else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
            browser.startRename()
        } else if (e.key === Qt.Key_Space && plain && typeSelect.typed === "") {
            browser.quickLook()
        } else {
            e.accepted = typeSelect.feed(e)
            return
        }
        e.accepted = true
    }
}
