import QtQuick
import ShelfKit
import ShelfShell
import "../dock"
import "DesktopLayout.js" as Layout

// The files in ~/Desktop on the wallpaper (IDEA.md 5.13), in columns from the top right corner. Click selects (Cmd or
// Shift adds), a drag on the wallpaper draws a selection, double-click opens, Return renames, Space is Quick Look,
// Cmd+Delete moves to the Trash, Cmd+Z undoes. Icons drag out as files; files dropped here (or on a folder here) move
// in, Option copies. Without a Sort By, every icon keeps the place it was given or dragged to.
// Everything refers to a file by its path, never by its row: rows shift whenever a file appears.
Item {
    id: icons
    property var blocked: []        // widget rectangles
    property bool ready: false      // the widget rectangles are known: places can be remembered
    property var selected: ({})     // file path -> true
    property string current: ""     // path: where the arrow keys start
    property string renaming: ""    // path
    readonly property int selectedCount: Object.keys(selected).length
    readonly property int hiddenCount: list.length - Object.keys(spots).length   // no room left on this screen

    FolderStack { id: files; stackId: "desktop"; path: "desktop" }
    readonly property alias sortBy: files.sortBy
    function setSort(s) { files.sortBy = s }
    onSortByChanged: DesktopFiles.sortBy = sortBy   // Finder's View menu in the menu bar
    Component.onDestruction: DesktopFiles.sortBy = ""

    // ---- layout
    readonly property rect area: Qt.rect(Tokens.desktopIconsMargin, Tokens.menuBarHeight + Tokens.desktopIconsTop,
        width - 2 * Tokens.desktopIconsMargin, height - Tokens.menuBarHeight - Tokens.desktopIconsTop - Tokens.widgetsBottomReserve)
    readonly property size cellSize: Qt.size(Tokens.desktopIconsCellWidth, Tokens.desktopIconsCellHeight)
    property var list: []           // the model's rows: { name, filePath, url, iconName, isDir, ... }
    property var spots: ({})        // path -> { x, y, col, row }; files without room are missing
    readonly property bool manual: sortBy === "none"
    function refresh() {
        const l = []
        for (let i = 0; i < files.count; ++i) l.push(files.get(i))
        const places = Layout.place(l.map((f) => f.name), manual ? DesktopFiles.spots : ({}), area, cellSize, blocked)
        const s = ({}), fresh = ({}), sel = ({})
        let known = true
        l.forEach((f, i) => {
            if (selected[f.filePath]) sel[f.filePath] = true
            if (f.filePath === keep) keep = ""
            if (!places[i]) return
            s[f.filePath] = places[i]
            if (!DesktopFiles.spots[f.name]) { fresh[f.name] = { col: places[i].col, row: places[i].row }; known = false }
        })
        list = l; spots = s
        if (keep === "" && Object.keys(sel).length !== selectedCount) selected = sel   // files that went away leave the selection
        if (keep === "" && current !== "" && !s[current]) current = Object.keys(sel)[0] || ""
        if (pendingRename !== "" && s[pendingRename]) {
            selected = ({ [pendingRename]: true }); current = pendingRename; renaming = pendingRename; pendingRename = ""
        }
        if (manual && ready && !known && width > 0) DesktopFiles.setSpots(fresh)
    }
    function relayout() { Qt.callLater(refresh) }
    onAreaChanged: relayout()
    onBlockedChanged: relayout()
    onReadyChanged: relayout()
    onManualChanged: relayout()
    Component.onCompleted: refresh()
    Connections {
        target: files
        function onRowsInserted() { icons.relayout() }
        function onRowsRemoved() { icons.relayout() }
        function onRowsMoved() { icons.relayout() }
        function onDataChanged() { icons.relayout() }
        function onModelReset() { icons.relayout() }
    }
    Connections { target: DesktopFiles; function onSpotsChanged() { icons.relayout() } }

    // puts files at these cells, or the nearest free ones
    function settle(wanted) {   // [{ name, col, row }]
        const cols = Math.floor(area.width / cellSize.width), rows = Math.floor(area.height / cellSize.height)
        const moving = ({}), taken = ({}), out = ({})
        for (const w of wanted) moving[w.name] = true
        for (const f of list) if (!moving[f.name] && spots[f.filePath]) taken[spots[f.filePath].col + "," + spots[f.filePath].row] = true
        for (const w of wanted) {
            let best = null, cost = Infinity
            for (let c = 0; c < cols; ++c) for (let r = 0; r < rows; ++r) {
                const d = (c - w.col) * (c - w.col) + (r - w.row) * (r - w.row)
                if (d >= cost || taken[c + "," + r]) continue
                const p = Layout.at(area, cellSize, c, r)
                if (blocked.some((b) => p.x < b.x + b.width && p.x + cellSize.width > b.x && p.y < b.y + b.height && p.y + cellSize.height > b.y)) continue
                best = { col: c, row: r }; cost = d
            }
            if (best) { out[w.name] = best; taken[best.col + "," + best.row] = true }
        }
        DesktopFiles.setSpots(out)
    }
    function cleanUp() {   // the default order again
        const places = Layout.place(list.map((f) => f.name), ({}), area, cellSize, blocked), out = ({})
        list.forEach((f, i) => { if (places[i]) out[f.name] = { col: places[i].col, row: places[i].row } })
        DesktopFiles.setSpots(out)
    }

    // two lines; a longer name loses the middle of its second one, not the end that tells it apart (macOS)
    FontMetrics { id: labelMetrics; font: Tokens.subheadlineStyleEmphasizedFont }
    function shorten(name) {
        const room = cellSize.width - 8, fits = (t) => labelMetrics.advanceWidth(t) <= room
        name = name.replace(/[\n\r\t]/g, " ")
        if (fits(name)) return name
        let n = name.length
        while (n > 1 && !fits(name.slice(0, n))) --n
        const space = name.lastIndexOf(" ", n)
        const first = name.slice(0, space > 0 ? space : n), rest = name.slice(first.length).trim()
        if (fits(rest)) return first + "\n" + rest
        const tail = rest.slice(-Tokens.desktopIconsNameTail)
        let k = Math.min(rest.length - tail.length, n)
        while (k > 0 && !fits(rest.slice(0, k) + "\u2026" + tail)) --k
        return first + "\n" + rest.slice(0, k) + "\u2026" + tail
    }

    // ---- selection (only what is on screen: Cmd+A, Cmd+Delete must not touch files nobody sees)
    function file(path) { return list.find((f) => f.filePath === path) || null }
    readonly property var shown: list.filter((f) => !!spots[f.filePath])
    function clear() {
        if (renaming !== "") forceActiveFocus()   // a click elsewhere keeps the name typed so far
        selected = ({}); current = ""; renaming = ""
    }
    function select(path, add) {
        const s = add ? Object.assign({}, selected) : ({})
        if (add && s[path]) delete s[path]; else s[path] = true
        selected = s
        current = path
    }
    function urls() { return shown.filter((f) => selected[f.filePath]).map((f) => f.url.toString()) }
    function selectBand(r) {
        const s = ({})
        for (const f of shown) {
            const p = spots[f.filePath]
            if (p.x + 18 < r.x + r.width && p.x + cellSize.width - 18 > r.x && p.y < r.y + r.height && p.y + cellSize.height - 12 > r.y)
                s[f.filePath] = true
        }
        selected = s
        current = Object.keys(s)[0] || ""
    }
    function openPath(path) {
        for (let i = 0; i < files.count; ++i) if (files.get(i).filePath === path) { files.open(i); return }
    }
    function openSelected() { for (const f of shown) if (selected[f.filePath]) openPath(f.filePath) }
    function trashSelected() { const u = urls(); if (u.length) { DesktopFiles.trash(u); clear() } }
    function menuFor(f, x, y) {
        if (!selected[f.filePath]) select(f.filePath, false)
        const one = selectedCount === 1
        ShellState.openContextMenu([
            { text: "Open", action: "desk:open" },
            { separator: true },
            { text: "Move to Trash", action: "desk:trash" },
            { separator: true },
            { text: "Get Info", action: "desk:info" },
            { text: "Rename", action: "desk:rename", disabled: !one },
            { text: "Duplicate", action: "desk:duplicate" },
            { text: one ? "Quick Look \u201c" + f.name + "\u201d" : "Quick Look " + selectedCount + " Items", action: "desk:quicklook" },
            { separator: true },
            { text: "Copy", action: "desk:copy" },
            { separator: true },
            { text: "Show in Finder", action: "desk:reveal", disabled: !one } ], x, y, false)
    }
    function beginRename() { const p = Object.keys(selected); if (p.length === 1 && spots[p[0]]) renaming = p[0] }
    function newFolder() { const p = DesktopFiles.newFolder(); if (p) pendingRename = p }
    Connections {
        target: DesktopFiles
        function onAction(verb) {
            if (verb === "open") icons.openSelected()
            else if (verb === "trash") icons.trashSelected()
            else if (verb === "info") DesktopFiles.getInfo(icons.urls())
            else if (verb === "rename") icons.beginRename()
            else if (verb === "duplicate") DesktopFiles.bring(icons.urls(), true)
            else if (verb === "copy") DesktopFiles.copy(icons.urls())
            else if (verb === "paste") DesktopFiles.paste()
            else if (verb === "cleanup") icons.cleanUp()
            else if (verb === "quicklook") DesktopFiles.quickLook(icons.urls(), 0)
            else if (verb === "reveal") { const u = icons.urls(); if (u.length) ShellState.revealFile(u[0]) }
            else if (verb.startsWith("sort:")) icons.setSort(verb.slice(5))
            else if (verb === "newfolder") icons.newFolder()
        }
        // dropped files sit where they were dropped
        function onBrought(paths, ok) {
            const cell = icons.dropCell
            icons.dropCell = null
            if (cell && icons.manual) icons.settle(paths.filter((p) => icons.isHere(p)).map((p) => ({ name: p.slice(p.lastIndexOf("/") + 1), col: cell.col, row: cell.row })))
        }
    }
    property string pendingRename: ""   // a new folder: named as soon as it appears
    property string keep: ""            // a renamed file the model doesn't list yet stays selected
    property var dropCell: null
    function isHere(path) { return DesktopFiles.allHere(["file://" + encodeURIComponent(path).replace(/%2F/g, "/")]) }

    // letters typed within a second select the first name that begins with them, as in Finder
    property string typed: ""
    Timer { id: typing; interval: 1000; onTriggered: icons.typed = "" }
    function typeSelect(text) {
        icons.typed += text.toLowerCase()
        typing.restart()
        const hits = icons.shown.filter((f) => f.name.toLowerCase().startsWith(icons.typed)).sort((a, b) => a.name.localeCompare(b.name))
        if (hits.length) icons.select(hits[0].filePath, false)
    }

    // ---- keyboard (the desktop surface has it after a click on the desktop)
    focus: true
    // Cmd+Delete is typed by keyd as Shift+Home, Backspace (delete to line start)
    property double shiftHomeAt: 0
    Keys.onPressed: (e) => {
        const cmd = e.modifiers & (Qt.MetaModifier | Qt.ControlModifier)
        const step = (dx, dy) => {
            const l = icons.shown, i = Layout.neighbour(l.map((f) => icons.spots[f.filePath]), l.findIndex((f) => f.filePath === icons.current), dx, dy)
            if (i >= 0) icons.select(l[i].filePath, false)
        }
        e.accepted = true
        if (e.key === Qt.Key_Home && (e.modifiers & Qt.ShiftModifier)) icons.shiftHomeAt = Date.now()
        else if (e.key === Qt.Key_Backspace && ((e.modifiers & Qt.MetaModifier) || Date.now() - icons.shiftHomeAt < 150)) icons.trashSelected()
        else if (cmd && e.key === Qt.Key_A) { const s = ({}); for (const f of icons.shown) s[f.filePath] = true; icons.selected = s }
        else if ((cmd && (e.key === Qt.Key_Down || e.key === Qt.Key_End || e.key === Qt.Key_O))) icons.openSelected()
        else if (cmd && e.key === Qt.Key_I) { if (icons.selectedCount) DesktopFiles.getInfo(icons.urls()) }
        else if (cmd && (e.modifiers & Qt.ShiftModifier) && e.key === Qt.Key_N) icons.newFolder()
        else if (cmd && e.key === Qt.Key_Z) (e.modifiers & Qt.ShiftModifier) ? DesktopFiles.redo() : DesktopFiles.undo()
        else if (cmd && e.key === Qt.Key_C) DesktopFiles.copy(icons.urls())
        else if (cmd && e.key === Qt.Key_V) DesktopFiles.paste()
        else if (cmd && e.key === Qt.Key_D) DesktopFiles.bring(icons.urls(), true)
        else if (e.key === Qt.Key_Left) step(-1, 0)
        else if (e.key === Qt.Key_Right) step(1, 0)
        else if (e.key === Qt.Key_Up) step(0, -1)
        else if (e.key === Qt.Key_Down) step(0, 1)
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) icons.beginRename()
        else if (cmd && e.key === Qt.Key_Y) { if (icons.selectedCount) DesktopFiles.quickLook(icons.urls(), 0) }
        else if (e.key === Qt.Key_Space) { if (icons.selectedCount) DesktopFiles.quickLook(icons.urls(), 0) }
        else if (e.key === Qt.Key_Escape) icons.clear()
        else if (!cmd && !(e.modifiers & Qt.AltModifier) && e.text > " ") icons.typeSelect(e.text)
        else e.accepted = false
    }

    function dropped(d, into, x, y) {
        const u = DesktopFiles.dropUrls(d.urls, d.getDataAsString("application/x-shelf-files")), copy = DesktopFiles.dropCopies(d.proposedAction, d.formats)
        d.accept(Qt.CopyAction)   // the files are moved here, not by the source app
        const cell = Layout.cellAt(area, cellSize, x, y)
        if (into === "" && !copy && DesktopFiles.allHere(u)) {   // moved about on the desktop
            const from = spots[dragPath]
            if (!manual || !from) return
            settle(shown.filter((f) => u.indexOf(f.url.toString()) >= 0)
                .map((f) => ({ name: f.name, col: cell.col + spots[f.filePath].col - from.col, row: cell.row + spots[f.filePath].row - from.row })))
            return
        }
        if (into === "") dropCell = cell
        DesktopFiles.bring(u, copy, into)
    }
    property string dragPath: ""   // the icon under the pointer when the drag began
    // One drag source for all icons: a row may go away during its drag. While files are dragged the icons take no presses:
    // the compositor keeps the button's release for itself, and an icon still waiting for it would ignore the next click.
    readonly property bool dragging: DesktopFiles.dragging
    property var dragImage: null
    function startDrag() { Qt.callLater(dragSource.begin) }
    Item {
        id: dragSource
        Drag.dragType: Drag.Automatic
        Drag.hotSpot: Qt.point(Tokens.desktopIconsSize / 2, Tokens.desktopIconsSize / 2)
        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
        Drag.proposedAction: Qt.MoveAction
        Drag.onDragFinished: { Drag.active = false; DesktopFiles.dragging = false }
        function begin() {
            const u = icons.urls()
            DesktopFiles.dragging = true
            if (!u.length) { DesktopFiles.dragging = false; return }
            Drag.mimeData = DesktopFiles.dragData(u)
            Drag.active = true   // the drag starts with the next turn of the event loop
        }
    }
    DropArea {
        anchors.fill: parent
        onEntered: (d) => d.accepted = d.hasUrls && DesktopFiles.canBring(DesktopFiles.dropUrls(d.urls, d.getDataAsString("application/x-shelf-files")))
        onDropped: (d) => icons.dropped(d, "", d.x, d.y)
    }

    Repeater {
        model: files
        delegate: Item {
            id: cell
            required property string name
            required property string filePath
            required property url url
            required property string iconName
            required property bool isDir
            required property date modified
            required property bool isImage
            readonly property var spot: icons.spots[filePath] || null
            readonly property bool on: !!icons.selected[filePath]
            readonly property bool editing: icons.renaming === filePath
            objectName: "desktopIcon"
            visible: spot !== null
            x: spot ? spot.x : 0; y: spot ? spot.y : 0
            width: Tokens.desktopIconsCellWidth; height: Tokens.desktopIconsCellHeight

            Rectangle {   // selection plate behind the icon
                visible: cell.on || folderDrop.containsDrag
                anchors.centerIn: art
                width: art.width + 8; height: width; radius: Tokens.desktopIconsPlateRadius
                color: Tokens.desktopIconsPlate
            }
            FileIcon {
                id: art
                anchors.horizontalCenter: parent.horizontalCenter
                y: 4
                size: Tokens.desktopIconsSize
                url: cell.url; iconName: cell.iconName; isImage: cell.isImage && cell.spot !== null; stamp: cell.modified.getTime(); fileName: cell.name
            }
            Rectangle {
                visible: cell.on && !cell.editing
                anchors.fill: label; anchors.leftMargin: (label.width - label.contentWidth) / 2 - 5; anchors.rightMargin: anchors.leftMargin; anchors.topMargin: -1; anchors.bottomMargin: -1
                radius: 4
                color: Tokens.accent
            }
            Text {
                id: label
                visible: !cell.editing
                y: art.y + art.height + 5
                width: parent.width - 4; x: 2
                horizontalAlignment: Text.AlignHCenter
                text: icons.shorten(cell.name)
                textFormat: Text.PlainText
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 2
                elide: Text.ElideRight
                font: Tokens.subheadlineStyleEmphasizedFont
                color: "white"
                style: cell.on ? Text.Normal : Text.Raised
                styleColor: Tokens.desktopIconsLabelShadow
            }
            Rectangle {
                visible: cell.editing
                y: label.y - 2; width: parent.width; height: field.implicitHeight + 6
                radius: 3
                color: Tokens.windowBackground
                border.width: 2; border.color: Tokens.accent
                TextInput {
                    id: field
                    anchors { left: parent.left; right: parent.right; margins: 4; verticalCenter: parent.verticalCenter }
                    font: Tokens.subheadlineStyleFont
                    color: Tokens.labelPrimary
                    selectionColor: Tokens.textHighlight; selectedTextColor: color
                    horizontalAlignment: TextInput.AlignHCenter
                    clip: true
                    onVisibleChanged: if (visible) {
                        text = cell.name
                        forceActiveFocus()
                        const dot = cell.isDir ? -1 : cell.name.lastIndexOf(".")
                        dot > 0 ? select(0, dot) : selectAll()   // the name without its extension
                    }
                    function done(save) {
                        if (icons.renaming !== cell.filePath) return
                        const to = text
                        icons.renaming = ""
                        icons.forceActiveFocus()
                        if (!save || to === cell.name) return
                        const now = DesktopFiles.rename(cell.filePath, to)
                        if (now === "") ShellState.playSound("alert")
                        else if (icons.selected[cell.filePath]) { icons.selected = ({ [now]: true }); icons.current = now; icons.keep = now }
                    }
                    Keys.onReturnPressed: done(true)
                    Keys.onEnterPressed: done(true)
                    Keys.onEscapePressed: done(false)
                    onActiveFocusChanged: if (!activeFocus) done(true)
                }
            }

            Item { id: dragProxy }   // the drag itself is icons.startDrag()
            DropArea {   // files dropped on a folder go into it
                id: folderDrop
                anchors.fill: art
                enabled: cell.isDir && cell.spot !== null && !cell.on
                onEntered: (d) => d.accepted = d.hasUrls && DesktopFiles.canBring(DesktopFiles.dropUrls(d.urls, d.getDataAsString("application/x-shelf-files")))
                onDropped: (d) => icons.dropped(d, cell.filePath, 0, 0)
            }
            MouseArea {
                id: ma
                anchors.fill: parent
                enabled: !cell.editing
                visible: !icons.dragging   // lets go of the press (enabled: false doesn't)
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                drag.target: dragProxy
                drag.threshold: 6
                drag.onActiveChanged: if (drag.active) icons.startDrag()
                property bool collapse: false   // a plain click on one of several selected icons selects just that one
                onPressed: (m) => {
                    ShellState.CloseAll()
                    WindowTracker.focusDesktop()
                    icons.forceActiveFocus()
                    collapse = false
                    if (m.button === Qt.RightButton) { icons.menuFor(icons.file(cell.filePath), cell.x + m.x, cell.y + m.y); return }
                    const add = m.modifiers & (Qt.ShiftModifier | Qt.MetaModifier | Qt.ControlModifier)
                    if (add || !cell.on) icons.select(cell.filePath, !!add)
                    else { icons.current = cell.filePath; collapse = icons.selectedCount > 1 }
                    icons.dragPath = cell.filePath
                    if (icons.selected[cell.filePath]) art.grabToImage((r) => { icons.dragImage = r; dragSource.Drag.imageSource = r.url })
                }
                onClicked: if (collapse) icons.select(cell.filePath, false)   // not after a drag
                onPositionChanged: (m) => { if (m.buttons & Qt.RightButton) ShellState.dragMenu(cell.x + m.x, cell.y + m.y, false) }
                onReleased: (m) => { if (m.button === Qt.RightButton) ShellState.dragMenu(cell.x + m.x, cell.y + m.y, true); dragProxy.x = 0; dragProxy.y = 0 }
                onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) icons.openPath(cell.filePath) }
            }
        }
    }
    // the screen is full: say so, and lead to the rest
    Rectangle {
        objectName: "desktopMore"
        visible: icons.hiddenCount > 0
        x: Tokens.desktopIconsMargin; y: icons.area.y + icons.area.height - height
        width: more.implicitWidth + 2 * Tokens.desktopIconsMargin; height: more.implicitHeight + Tokens.desktopIconsMargin
        radius: height / 2
        color: Tokens.desktopIconsPlate
        Text {
            id: more
            anchors.centerIn: parent
            text: icons.hiddenCount === 1 ? "1 more item in the Desktop folder" : icons.hiddenCount + " more items in the Desktop folder"
            font: Tokens.subheadlineStyleEmphasizedFont
            color: "white"
        }
        TapHandler { onTapped: files.openFolder() }
    }
    onVisibleChanged: if (!visible) clear()
}
