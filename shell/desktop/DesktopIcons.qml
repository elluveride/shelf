import QtQuick
import ShelfKit
import ShelfShell
import "../dock"
import "DesktopLayout.js" as Layout

// The files in ~/Desktop on the wallpaper (IDEA.md 5.13), in columns from the top right corner. Click selects (Cmd or
// Shift adds), a drag on the wallpaper draws a selection, double-click opens, Return renames, Space is Quick Look,
// Cmd+Delete moves to the Trash. Icons drag out as files; files dropped here move in (Option copies).
Item {
    id: icons
    property var blocked: []        // widget rectangles
    property var selected: ({})     // file path -> true
    property int current: -1
    property string renaming: ""    // path
    property int menuRow: -1
    readonly property int selectedCount: Object.keys(selected).length

    FolderStack { id: files; stackId: "desktop"; path: "desktop" }
    readonly property alias sortBy: files.sortBy
    function setSort(s) { files.sortBy = s }

    readonly property var spots: Layout.positions(files.count, Qt.rect(Tokens.desktopIconsMargin, Tokens.menuBarHeight + Tokens.desktopIconsTop,
        width - 2 * Tokens.desktopIconsMargin, height - Tokens.menuBarHeight - Tokens.desktopIconsTop - Tokens.widgetsBottomReserve),
        Qt.size(Tokens.desktopIconsCellWidth, Tokens.desktopIconsCellHeight), blocked)

    function item(row) { return files.get(row) }
    function clear() { selected = ({}); current = -1; renaming = "" }
    function select(row, add) {
        const p = item(row).filePath, s = add ? Object.assign({}, selected) : ({})
        if (add && s[p]) delete s[p]; else s[p] = true
        selected = s
        current = row
    }
    function urls() {
        const out = []
        for (let i = 0; i < files.count; ++i) if (selected[item(i).filePath]) out.push(item(i).url.toString())
        return out
    }
    function selectBand(r) {
        const s = ({})
        for (let i = 0; i < spots.length; ++i) {
            const p = spots[i]
            if (p.x + 18 < r.x + r.width && p.x + Tokens.desktopIconsCellWidth - 18 > r.x && p.y < r.y + r.height && p.y + Tokens.desktopIconsCellHeight - 12 > r.y)
                s[item(i).filePath] = true
        }
        selected = s
    }
    function openSelected() { for (let i = 0; i < files.count; ++i) if (selected[item(i).filePath]) files.open(i) }
    function trashSelected() { const u = urls(); if (u.length) { ShellState.trashFiles(u); clear() } }
    function menuFor(row, x, y) {
        if (!selected[item(row).filePath]) select(row, false)
        const one = selectedCount === 1
        ShellState.openContextMenu([
            { text: "Open", action: "desk:open" },
            { separator: true },
            { text: "Move to Trash", action: "desk:trash" },
            { separator: true },
            { text: "Get Info", action: "desk:info" },
            { text: "Rename", action: "desk:rename", disabled: !one },
            { text: one ? "Quick Look \u201c" + item(row).name + "\u201d" : "Quick Look " + selectedCount + " Items", action: "desk:quicklook" },
            { separator: true },
            { text: "Show in Finder", action: "desk:reveal", disabled: !one } ], x, y, false)
    }
    function beginRename() { if (selectedCount === 1 && current >= 0) renaming = item(current).filePath }
    Connections {
        target: DesktopFiles
        function onAction(verb) {
            if (verb === "open") icons.openSelected()
            else if (verb === "trash") icons.trashSelected()
            else if (verb === "info") DesktopFiles.getInfo(icons.urls())
            else if (verb === "rename") icons.beginRename()
            else if (verb === "quicklook") DesktopFiles.quickLook(icons.urls(), 0)
            else if (verb === "reveal") files.reveal(icons.current)
            else if (verb.startsWith("sort:")) icons.setSort(verb.slice(5))
            else if (verb === "newfolder") { const p = DesktopFiles.newFolder(); if (p) { icons.selected = ({ [p]: true }); icons.pendingRename = p } }
        }
    }
    property string pendingRename: ""   // a new folder: named as soon as it appears
    Connections {
        target: files
        function onCountChanged() {
            if (icons.pendingRename === "") return
            for (let i = 0; i < files.count; ++i)
                if (icons.item(i).filePath === icons.pendingRename) { icons.current = i; icons.renaming = icons.pendingRename; icons.pendingRename = "" }
        }
    }

    // ---- keyboard (the desktop surface has it after a click on the desktop)
    focus: true
    // Cmd+Delete is typed by keyd as Shift+Home, Backspace (delete to line start)
    property double shiftHomeAt: 0
    Keys.onPressed: (e) => {
        const cmd = e.modifiers & (Qt.MetaModifier | Qt.ControlModifier)
        const step = (dx, dy) => { const i = Layout.neighbour(icons.spots, icons.current, dx, dy); if (i >= 0) icons.select(i, false) }
        e.accepted = true
        if (e.key === Qt.Key_Home && (e.modifiers & Qt.ShiftModifier)) icons.shiftHomeAt = Date.now()
        else if (e.key === Qt.Key_Backspace && ((e.modifiers & Qt.MetaModifier) || Date.now() - icons.shiftHomeAt < 150)) icons.trashSelected()
        else if (cmd && e.key === Qt.Key_A) { const s = ({}); for (let i = 0; i < files.count; ++i) s[icons.item(i).filePath] = true; icons.selected = s }
        else if ((cmd && (e.key === Qt.Key_Down || e.key === Qt.Key_End || e.key === Qt.Key_O))) icons.openSelected()
        else if (cmd && e.key === Qt.Key_I) { if (icons.selectedCount) DesktopFiles.getInfo(icons.urls()) }
        else if (e.key === Qt.Key_Left) step(-1, 0)
        else if (e.key === Qt.Key_Right) step(1, 0)
        else if (e.key === Qt.Key_Up) step(0, -1)
        else if (e.key === Qt.Key_Down) step(0, 1)
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) icons.beginRename()
        else if (e.key === Qt.Key_Space) { if (icons.selectedCount) DesktopFiles.quickLook(icons.urls(), 0) }
        else if (e.key === Qt.Key_Escape) icons.clear()
        else e.accepted = false
    }

    DropArea {
        anchors.fill: parent
        onEntered: (d) => d.accepted = d.hasUrls
        onDropped: (d) => {
            DesktopFiles.bring(d.urls.map((u) => u.toString()), !!(d.supportedActions & Qt.CopyAction) && d.proposedAction === Qt.CopyAction)
            d.accept(Qt.CopyAction)   // the files are moved here, not by the source app
        }
    }

    Repeater {
        model: files
        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string filePath
            required property url url
            required property string iconName
            required property bool isImage
            readonly property var spot: icons.spots[index] || null
            readonly property bool on: !!icons.selected[filePath]
            readonly property bool editing: icons.renaming === filePath
            objectName: "desktopIcon"
            visible: spot !== null
            x: spot ? spot.x : 0; y: spot ? spot.y : 0
            width: Tokens.desktopIconsCellWidth; height: Tokens.desktopIconsCellHeight

            Rectangle {   // selection plate behind the icon
                visible: cell.on
                anchors.centerIn: art
                width: art.width + 8; height: width; radius: Tokens.desktopIconsPlateRadius
                color: Tokens.desktopIconsPlate
            }
            FileIcon {
                id: art
                anchors.horizontalCenter: parent.horizontalCenter
                y: 4
                size: Tokens.desktopIconsSize
                url: cell.url; iconName: cell.iconName; isImage: cell.isImage; fileName: cell.name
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
                text: cell.name
                wrapMode: Text.Wrap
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
                    selectionColor: Tokens.accent
                    horizontalAlignment: TextInput.AlignHCenter
                    clip: true
                    onVisibleChanged: if (visible) {
                        text = cell.name
                        forceActiveFocus()
                        const dot = cell.iconName === "folder" ? -1 : cell.name.lastIndexOf(".")
                        dot > 0 ? select(0, dot) : selectAll()   // the name without its extension
                    }
                    function done(save) {
                        if (icons.renaming !== cell.filePath) return
                        const to = text
                        icons.renaming = ""
                        icons.forceActiveFocus()
                        if (save && to !== cell.name && !DesktopFiles.rename(cell.filePath, to)) ShellState.playSound("alert")
                    }
                    Keys.onReturnPressed: done(true)
                    Keys.onEnterPressed: done(true)
                    Keys.onEscapePressed: done(false)
                    onActiveFocusChanged: if (!activeFocus) done(true)
                }
            }

            Item {
                id: dragProxy
                property string uris
                Drag.active: ma.drag.active
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
                Drag.proposedAction: Qt.MoveAction
                Drag.mimeData: ({ "text/uri-list": uris })
                Drag.hotSpot: Qt.point(art.width / 2, art.height / 2)
            }
            MouseArea {
                id: ma
                anchors.fill: parent
                enabled: !cell.editing
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                drag.target: dragProxy
                drag.threshold: 6
                property bool collapse: false   // a plain click on one of several selected icons selects just that one
                onPressed: (m) => {
                    ShellState.CloseAll()
                    WindowTracker.focusDesktop()
                    icons.forceActiveFocus()
                    collapse = false
                    if (m.button === Qt.RightButton) { icons.menuFor(cell.index, cell.x + m.x, cell.y + m.y); return }
                    const add = m.modifiers & (Qt.ShiftModifier | Qt.MetaModifier | Qt.ControlModifier)
                    if (add || !cell.on) icons.select(cell.index, !!add)
                    else { icons.current = cell.index; collapse = icons.selectedCount > 1 }
                    dragProxy.uris = icons.urls().join("\r\n") + "\r\n"
                    art.grabToImage((r) => dragProxy.Drag.imageSource = r.url)
                }
                onClicked: if (collapse) icons.select(cell.index, false)   // not after a drag
                onReleased: { dragProxy.x = 0; dragProxy.y = 0 }
                onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) files.open(cell.index) }
            }
        }
    }
    onVisibleChanged: if (!visible) clear()
}
