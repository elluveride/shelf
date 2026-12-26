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
    readonly property MenuBlink blink: MenuBlink {}
    // the row the pointer or the keyboard is on; subAt: the one in the open submenu
    property int at: -1
    property int subAt: -1
    function works(list, i) { return i >= 0 && i < list.length && !list[i].sep && list[i].enabled !== false }
    function next(list, from, by) {
        let i = from < 0 ? (by > 0 ? 0 : list.length - 1) : from + by
        while (i >= 0 && i < list.length && !works(list, i)) i += by
        return works(list, i) ? i : from
    }
    function key(e) {   // arrows, Return or Space, the beginning of a name; Right and Left for a submenu; Escape
        if (blink.running) { e.accepted = true; return }
        const inSub = subMenu.opened && subAt >= 0, list = inSub ? subMenu.items : entries, i = inSub ? subAt : at
        const go = (n) => { if (inSub) subAt = n; else { at = n; subMenu.close() } }
        const enter = () => { openSub(rowsOf.itemAt(at), entries[at].sub); subAt = next(subMenu.items, -1, 1) }
        e.accepted = true
        if (e.key === Qt.Key_Down) go(next(list, i, 1))
        else if (e.key === Qt.Key_Up) go(next(list, i, -1))
        else if (e.key === Qt.Key_Home) go(next(list, -1, 1))
        else if (e.key === Qt.Key_End) go(next(list, -1, -1))
        else if (e.key === Qt.Key_Right) { if (!inSub && works(list, i) && list[i].sub) enter() }
        else if (e.key === Qt.Key_Left) { if (inSub) subMenu.close() }
        else if (e.key === Qt.Key_Escape) { if (inSub) subMenu.close(); else close() }
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) {
            if (!works(list, i)) return
            if (list[i].sub) enter(); else choose(list[i].run)
        } else if (e.text.length === 1 && e.text > " ") {
            const c = e.text.toLowerCase(), order = list.map((x, n) => (i + 1 + n) % list.length)
            const n = order.find((x) => works(list, x) && list[x].text.toLowerCase().startsWith(c))
            if (n !== undefined) go(n)
        } else e.accepted = false
    }
    onAboutToShow: { chosen = false; at = -1; blink.ready() }
    onAboutToHide: blink.stop()
    exit: MenuExit { chosen: menu.chosen }
    function choose(run) { blink.choose(() => { chosen = true; subMenu.close(); close(); run() }) }

    function popupAt(px, py, k) {
        kind = k
        x = Math.min(px, browser.width - implicitWidth - 8)
        y = Math.min(py, browser.height - implicitHeight - 8)
        open()
    }
    readonly property var b: browser
    readonly property var tagColors: [["Red", Tokens.finderTagRed], ["Orange", Tokens.finderTagOrange], ["Yellow", Tokens.finderTagYellow],
                                      ["Green", Tokens.finderTagGreen], ["Blue", Tokens.finderTagBlue], ["Purple", Tokens.finderTagPurple],
                                      ["Gray", Tokens.finderTagGray]]
    readonly property bool hasSel: b.selectionCount > 0
    readonly property var entries: {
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
            { text: "Ask Jarvis", enabled: hasSel && (b.selectedTargets()[0] || "").startsWith("file:"), run: () => FileOps.askJarvis(b.selectedTargets()) },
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
        if (kind === "item") return itemCmds
        if (kind === "background") return bgCmds.concat([{ sep: true }], view)
        // toolbar "…" (actions): what the selection allows, then the view toggles
        return [{ text: "New Folder", enabled: b.writable, run: () => b.newFolder() }, { sep: true }]
            .concat(hasSel ? itemCmds.filter(c => c.text !== "Open With").concat([{ sep: true }]) : [], view)
    }

    // a submenu (Open With, Sort By) beside its row
    C.Popup {
        id: subMenu
        property var items: []
        padding: 5
        focus: false   // the keys stay with the menu, which hands them on
        onClosed: menu.subAt = -1
        closePolicy: C.Popup.CloseOnPressOutsideParent
        enter: MenuEnter {}
        exit: MenuExit { chosen: menu.chosen }
        background: Rectangle { radius: 10; color: Tokens.settingsMenu; border.width: 1; border.color: Tokens.settingsMenuStroke }
        contentItem: Column {
            width: 220
            Repeater {
                model: subMenu.items
                Item {
                    id: sit
                    required property var modelData
                    required property int index
                    readonly property bool lit: menu.subAt === index && enabled && menu.blink.lit
                    Accessible.ignored: !!modelData.sep
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.text || ""
                    Accessible.checked: !!modelData.checked
                    Accessible.focused: menu.subAt === index
                    width: 220; height: modelData.sep ? 11 : Tokens.settingsMenuItemHeight
                    enabled: !modelData.sep
                    Rectangle { visible: !!sit.modelData.sep; anchors.centerIn: parent; width: parent.width - 20; height: 1; color: Tokens.separator }
                    Rectangle {
                        visible: !!sit.modelData.dot
                        x: 26; anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.finderTagDot; height: width; radius: width / 2
                        color: sit.modelData.dot || "transparent"
                    }
                    Rectangle { z: -1; visible: sit.lit; anchors.fill: parent; radius: 5; color: Tokens.accent }
                    SFSymbol {
                        visible: !!sit.modelData.checked
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        name: "checkmark"; pointSize: 10
                        color: sit.lit ? "white" : Tokens.labelPrimary
                    }
                    Text {
                        x: sit.modelData.dot ? 26 + Tokens.finderTagDot + 8 : 22; width: parent.width - x - 8; anchors.verticalCenter: parent.verticalCenter
                        text: sit.modelData.text || ""; font: Tokens.bodyFont; elide: Text.ElideRight
                        color: sit.lit ? "white" : Tokens.labelPrimary
                    }
                    HoverHandler { onHoveredChanged: if (!menu.blink.running) { if (hovered) menu.subAt = sit.index; else if (menu.subAt === sit.index) menu.subAt = -1 } }
                    TapHandler { onTapped: menu.choose(sit.modelData.run) }
                }
            }
        }
    }
    function openSub(row, items) {
        subMenu.items = items
        const p = row.mapToItem(menu.contentItem, row.width, 0)
        subMenu.parent = menu.contentItem
        subMenu.x = p.x + 4
        subMenu.y = p.y - 5
        subMenu.open()
    }
    onClosed: subMenu.close()
    // a click in another window or on the desktop closes a menu (macOS); this one is part of the window, so nothing else tells it
    readonly property bool windowActive: browser ? browser.Window.active : false
    onWindowActiveChanged: if (!windowActive) close()

    background: Rectangle {
        radius: 10
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
    }
    contentItem: Column {
        width: 220
        focus: true
        Accessible.role: Accessible.PopupMenu
        Keys.onPressed: (e) => menu.key(e)
        Repeater {
            id: rowsOf
            model: menu.entries
            Item {
                id: it
                required property var modelData
                required property int index
                readonly property bool ok: modelData.enabled !== false
                readonly property bool lit: menu.at === index && ok && !modelData.sep && menu.blink.lit
                Accessible.ignored: !!modelData.sep
                Accessible.role: Accessible.MenuItem
                Accessible.name: modelData.text || ""
                Accessible.checked: !!modelData.checked
                Accessible.focused: menu.at === index && menu.subAt < 0
                width: 220
                height: modelData.sep ? 11 : Tokens.settingsMenuItemHeight
                Rectangle {
                    visible: !!it.modelData.sep
                    anchors.centerIn: parent
                    width: parent.width - 20; height: 1
                    color: Tokens.separator
                }
                Rectangle {
                    visible: it.lit
                    anchors.fill: parent
                    radius: 5
                    color: Tokens.accent
                }
                Rectangle {   // tag colour
                    visible: !!it.modelData.dot
                    x: 30; anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.finderTagDot; height: width; radius: width / 2
                    color: it.modelData.dot || "transparent"
                }
                SFSymbol {
                    visible: !!it.modelData.checked
                    x: 6; anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"; pointSize: 10
                    color: it.lit ? "white" : Tokens.labelPrimary
                }
                Text {
                    visible: !it.modelData.sep
                    x: it.modelData.dot ? 30 + Tokens.finderTagDot + 8 : 22; anchors.verticalCenter: parent.verticalCenter
                    text: it.modelData.text || ""
                    font: Tokens.bodyFont
                    color: !it.ok ? Tokens.labelTertiary : it.lit ? "white" : Tokens.labelPrimary
                }
                SFSymbol {
                    visible: !!it.modelData.sub
                    anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                    name: "chevron.right"; pointSize: 9
                    color: !it.ok ? Tokens.labelTertiary : it.lit ? "white" : Tokens.labelSecondary
                }
                HoverHandler {
                    id: hover; enabled: !it.modelData.sep
                    onHoveredChanged: {
                        if (menu.blink.running) return
                        if (!hovered) { if (menu.at === it.index && !subMenu.opened) menu.at = -1; return }   // stays lit beside its open submenu
                        menu.at = it.index
                        if (it.modelData.sub && it.ok) menu.openSub(it, it.modelData.sub)
                        else subMenu.close()
                    }
                }
                TapHandler {
                    enabled: !it.modelData.sep && it.ok
                    onTapped: {
                        if (it.modelData.sub) { menu.openSub(it, it.modelData.sub); return }
                        menu.choose(it.modelData.run)
                    }
                }
            }
        }
    }
}
