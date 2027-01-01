import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Finder's menus inside the window: item / background context menus, the toolbar Actions (…) menu and the
// Group (sort) menu. Golden Gate menu look: rounded panel, 22 pt rows, accent highlight, separators.
C.Popup {
    id: menu
    required property var browser
    property string kind: "item"
    padding: 5
    modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
    focus: true
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    enter: MenuEnter {}
    property bool chosen: false
    margins: 8   // inside the window; what doesn't fit scrolls
    readonly property real roomy: (browser && browser.Window.window ? browser.Window.window.height : 10000) - 2 * (margins + padding)
    onAboutToShow: { chosen = false; rowsOf.at = -1; aim.reset(); waiting = -1 }
    exit: MenuExit { chosen: menu.chosen }
    function run(what) { chosen = true; subMenu.close(); close(); what() }
    // on the way to the open submenu the rows in between leave it alone (MenuAim.qml)
    property int waiting: -1
    MenuAim { id: aim; onSettled: { const i = menu.waiting; menu.waiting = -1; if (i >= 0 && subMenu.visible && subList.at < 0) rowsOf.pointTo(i) } }
    function key(e) {   // Right and Left for a submenu, Escape; the rest is the list's
        const inSub = subMenu.opened && subList.at >= 0
        e.accepted = true
        if (rowsOf.blink.running || subList.blink.running) return
        if (e.key === Qt.Key_Right) { if (!inSub && rowsOf.at >= 0 && entries[rowsOf.at].sub) rowsOf.choose(rowsOf.at), subList.toEnd(1) }
        else if (e.key === Qt.Key_Left) { if (inSub) subMenu.close() }
        else if (e.key === Qt.Key_Escape) { if (inSub) subMenu.close(); else close() }
        else {
            const was = rowsOf.at, enters = (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) && !inSub && was >= 0 && !!entries[was].sub
            e.accepted = (inSub ? subList : rowsOf).key(e)
            if (enters && subMenu.visible) subList.toEnd(1)
            else if (!inSub && rowsOf.at !== was) subMenu.close()
        }
    }

    function popupAt(px, py, k) {
        kind = k
        live = true
        x = Math.min(px, browser.width - implicitWidth - 8)
        y = py
        open()
    }
    readonly property var b: browser
    readonly property var tagColors: [["Red", Tokens.finderTagRed], ["Orange", Tokens.finderTagOrange], ["Yellow", Tokens.finderTagYellow],
                                      ["Green", Tokens.finderTagGreen], ["Blue", Tokens.finderTagBlue], ["Purple", Tokens.finderTagPurple],
                                      ["Gray", Tokens.finderTagGray]]
    readonly property bool hasSel: b.selectionCount > 0
    property bool live: false   // its rows exist while it is open: made anew with every step of the selection they took most of a frame's time
    readonly property var entries: {
        if (!live) return []
        const by = b.app.sortKeys
        const sortMenu = by.map(k => ({ text: k[1], checked: b.sortRole === k[0] && !b.placed, run: () => b.setSort(k[0]) }))
            .concat([{ sep: true },
                     { text: "Ascending", checked: b.sortAscending, run: () => b.setOption("sortAscending", true) },
                     { text: "Descending", checked: !b.sortAscending, run: () => b.setOption("sortAscending", false) }])
        const groupMenu = [["", "None"]].concat(by).map(k => ({ text: k[1], checked: b.groupBy === k[0], run: () => b.setOption("groupBy", k[0]) }))
        const arrange = b.view === "icons" && b.writable && b.groupBy === "" ? [
            { text: hasSel ? "Clean Up Selection" : "Clean Up", enabled: b.placed, run: () => b.cleanUp() },
            { text: "Clean Up By", sub: by.map(k => ({ text: k[1], run: () => b.cleanUpBy(k[0]) })) }] : []
        if (kind === "smart") return [{ text: "Open", run: () => b.go(b.smartUrl) }, { sep: true }, { text: "Delete Smart Folder", run: () => b.deleteSmartFolder() }]
        if (kind === "sort") return groupMenu.concat([{ sep: true }, { text: "Sort By", sub: sortMenu }])
        const tagUrls = b.selectedTargets()
        const tagMenu = kind !== "background" ? menu.tagColors.map(t => ({ text: t[0], dot: t[1], enabled: hasSel && (tagUrls[0] || "").startsWith("file:"),
            checked: tagUrls.length > 0 && tagUrls.every(u => FileOps.tags(u).indexOf(t[0]) >= 0), run: () => b.invertTag(t[0]) })) : []
        if (kind === "tags") return tagMenu
        const view = [
            { text: FinderConfig.showPathBar ? "Hide Path Bar" : "Show Path Bar", run: () => { FinderConfig.showPathBar = !FinderConfig.showPathBar } },
            { text: FinderConfig.showStatusBar ? "Hide Status Bar" : "Show Status Bar", run: () => { FinderConfig.showStatusBar = !FinderConfig.showStatusBar } },
            { text: FinderConfig.showHidden ? "Hide Hidden Files" : "Show Hidden Files", run: () => { FinderConfig.showHidden = !FinderConfig.showHidden } }]
        const one = b.selectionCount === 1
        const oneEntry = one ? b.entryFor(b.selectedUrls()[0]) : null
        const apps = kind === "item" ? b.openWithApps() : []
        const itemCmds = b.inTrash ? [
            { text: "Put Back", enabled: hasSel, run: () => b.putBack() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
            { sep: true },
            { text: "Empty Trash", enabled: FileOps.trashFull, run: () => b.app.confirmEmptyTrash() }] : [
            { text: "Open", enabled: hasSel, run: () => b.openSelection() },
        ].concat(oneEntry && oneEntry.isDir ? [{ text: "Open in New Tab", run: () => b.openInTab() }] : [], b.aliasSelected ? [{ text: "Show Original", run: () => b.showOriginal() }] : [], [
            { text: "Open With", enabled: apps.length > 0,
              sub: apps.map(a => ({ text: a.name + (a.isDefault ? " (default)" : ""), run: () => b.openWith(a.id) })) },
            { sep: true },
            { text: "Move to Trash", enabled: b.canModify, run: () => b.trashSelection() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { text: one || !hasSel ? "Rename" : "Rename " + b.selectionCount + " Items\u2026", enabled: hasSel && b.writable, run: () => b.startRename() },
            { text: "New Folder with Selection", enabled: b.canModify && b.writable, run: () => b.newFolderWith() },
            { text: "Compress" + b.app.quoted(b), enabled: b.canModify && b.writable, run: () => b.compress() },
            { text: "Duplicate", enabled: b.canModify, run: () => b.duplicate() },
            { text: "Make Alias", enabled: b.canModify && b.writable, run: () => b.makeAlias() },
            { text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
            { sep: true },
            { text: "Tags", enabled: b.canModify, sub: tagMenu },
            { text: "Ask Jarvis", enabled: hasSel && (b.selectedTargets()[0] || "").startsWith("file:"), run: () => FileOps.askJarvis(b.selectedTargets()) }],
            FileOps.phone !== "" ? [{ text: "Send to \u201c" + FileOps.phone + "\u201d", enabled: hasSel && b.selectedTargets().every(u => u.startsWith("file:")) && !(oneEntry && oneEntry.isDir),
              run: () => FileOps.sendToPhone(b.selectedTargets()) }] : [], [
            { sep: true },
            { text: "Copy" + b.app.quoted(b), enabled: hasSel, run: () => b.copySelection() },
            { text: "Copy as Pathname", enabled: hasSel, run: () => b.copyPaths() }])
        const bgCmds = [
            { text: "New Folder", enabled: b.writable, run: () => b.newFolder() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { sep: true },
            { text: "Paste Item", enabled: b.writable && FileOps.canPaste, run: () => b.paste(false) },
            { sep: true },
            { text: "Group By", sub: groupMenu },
            { text: "Sort By", sub: sortMenu },
        ].concat(arrange, [
            { text: "Show View Options", run: () => b.app.viewOptions(b.window) }])
        if (b.inTrash)
            bgCmds.push({ sep: true }, { text: "Empty Trash", enabled: FileOps.trashFull, run: () => b.app.confirmEmptyTrash() })
        if (kind === "share")   // no share sheet on Linux: the useful hand-offs for the selection
            return [{ text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
                    { text: "Open", enabled: hasSel, run: () => b.openSelection() },
                    { text: "Copy", enabled: hasSel, run: () => b.copySelection() },
                    { text: "Copy as Pathname", enabled: hasSel, run: () => b.copyPaths() }]
                .concat(FileOps.phone !== "" ? [{ text: "Send to \u201c" + FileOps.phone + "\u201d", enabled: hasSel && b.selectedTargets().every(u => u.startsWith("file:")),
                                                run: () => FileOps.sendToPhone(b.selectedTargets()) }] : [])
        if (kind === "item") return itemCmds
        if (kind === "background") return bgCmds.concat([{ sep: true }], view)
        // toolbar "…" (actions): what the selection allows, then the view toggles
        return [{ text: "New Folder", enabled: b.writable, run: () => b.newFolder() }, { sep: true }]
            .concat(hasSel ? itemCmds.filter(c => c.text !== "Open With").concat([{ sep: true }]) : [], view)
    }

    // a submenu (Open With, Sort By) beside its row
    C.Popup {
        id: subMenu
        parent: rowsOf
        property var items: []
        padding: 5
        margins: menu.margins
        focus: false   // the keys stay with the menu, which hands them on
        onAboutToShow: subList.at = -1
        closePolicy: C.Popup.CloseOnPressOutsideParent
        enter: MenuEnter {}
        exit: MenuExit { chosen: menu.chosen }
        background: Rectangle { radius: 10; color: Tokens.settingsMenu; border.width: 1; border.color: Tokens.settingsMenuStroke }
        contentItem: MenuList {
            id: subList
            open: subMenu.visible
            items: subMenu.items
            fixedWidth: 220; rowRadius: 5; textLeft: 22; maxHeight: menu.roomy
            onPicked: (i) => menu.run(subMenu.items[i].run)
        }
    }
    function openSub(i) {
        const items = entries[i].sub, row = rowsOf.rowItem(i)
        if (subMenu.visible && subMenu.items === items) return
        subMenu.items = items
        const p = row.mapToItem(rowsOf, row.width, 0), right = rowsOf.mapToItem(null, p.x + 4, 0).x
        const w = subList.implicitWidth + 2 * subMenu.padding
        subMenu.x = right + w > browser.Window.window.width - menu.margins ? -w - 4 : p.x + 4   // no room on the right: on the left
        subMenu.y = p.y - 5
        aim.reset(); waiting = -1
        subMenu.open()
    }
    onClosed: { subMenu.close(); live = false }
    // a click in another window or on the desktop closes a menu (macOS); this one is part of the window, so nothing else tells it
    readonly property bool windowActive: browser ? browser.Window.active : false
    onWindowActiveChanged: if (!windowActive) close()

    background: Rectangle {
        radius: 10
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
    }
    contentItem: MenuList {
        id: rowsOf
        focus: true
        Keys.priority: Keys.BeforeItem
        Keys.onPressed: (e) => menu.key(e)
        open: menu.visible
        items: menu.entries
        fixedWidth: 220; rowRadius: 5; textLeft: 22; maxHeight: menu.roomy
        keep: subMenu.visible
        holdsBack: (i, x, y) => {
            if (!subMenu.visible) return false
            const p = subList.mapToItem(rowsOf, -subMenu.padding, -subMenu.padding)
            if (!aim.heading(x, y, { x: p.x, y: p.y, width: subList.width + 2 * subMenu.padding, height: subList.height + 2 * subMenu.padding })) return false
            menu.waiting = i
            return true
        }
        onPointed: (i) => { menu.waiting = -1; if (i >= 0 && menu.entries[i].sub) menu.openSub(i); else subMenu.close() }
        onWantsSub: (i) => menu.openSub(i)
        onPicked: (i) => menu.run(menu.entries[i].run)
        onDroppedOutside: if (!subMenu.visible || subList.at < 0) menu.close()
    }
}
