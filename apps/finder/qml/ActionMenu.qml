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
    modal: false
    focus: true
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    enter: MenuEnter {}
    property bool chosen: false
    readonly property MenuBlink blink: MenuBlink {}
    onAboutToShow: chosen = false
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
        const sortItem = (key, title) => ({ text: title, checked: b.activeModel && b.activeModel.sortRole === key,
                                            run: () => { b.activeModel.sortRole = key } })
        if (kind === "sort")
            return [sortItem("name", "Name"), sortItem("kind", "Kind"), sortItem("modified", "Date Modified"), sortItem("size", "Size"),
                    { sep: true },
                    { text: "Ascending", checked: b.activeModel && b.activeModel.sortAscending, run: () => { b.activeModel.sortAscending = true } },
                    { text: "Descending", checked: b.activeModel && !b.activeModel.sortAscending, run: () => { b.activeModel.sortAscending = false } }]
        const view = [
            { text: FinderConfig.showPathBar ? "Hide Path Bar" : "Show Path Bar", run: () => { FinderConfig.showPathBar = !FinderConfig.showPathBar } },
            { text: FinderConfig.showStatusBar ? "Hide Status Bar" : "Show Status Bar", run: () => { FinderConfig.showStatusBar = !FinderConfig.showStatusBar } },
            { text: FinderConfig.showHidden ? "Hide Hidden Files" : "Show Hidden Files", run: () => { FinderConfig.showHidden = !FinderConfig.showHidden } }]
        const one = b.selectionCount === 1
        const sortMenu = [sortItem("name", "Name"), sortItem("kind", "Kind"), sortItem("modified", "Date Modified"), sortItem("size", "Size")]
        const apps = kind === "item" ? b.openWithApps() : []
        const itemCmds = b.inTrash ? [
            { text: "Put Back", enabled: hasSel, run: () => b.putBack() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
            { sep: true },
            { text: "Empty Trash", enabled: FileOps.trashFull, run: () => b.app.confirmEmptyTrash() }] : [
            { text: "Open", enabled: hasSel, run: () => b.openSelection() },
            { text: "Open With", enabled: apps.length > 0,
              sub: apps.map(a => ({ text: a.name + (a.isDefault ? " (default)" : ""), run: () => b.openWith(a.id) })) },
            { sep: true },
            { text: "Move to Trash", enabled: b.canModify, run: () => b.trashSelection() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { text: "Rename", enabled: one && b.writable, run: () => b.startRename() },
            { text: "Compress" + b.app.quoted(b), enabled: b.canModify && b.writable, run: () => b.compress() },
            { text: "Duplicate", enabled: b.canModify, run: () => b.duplicate() },
            { text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
            { sep: true },
            { text: "Ask Jarvis", enabled: hasSel && (b.selectedTargets()[0] || "").startsWith("file:"), run: () => FileOps.askJarvis(b.selectedTargets()) },
            { sep: true },
            { text: "Copy" + b.app.quoted(b), enabled: hasSel, run: () => b.copySelection() },
            { text: "Copy as Pathname", enabled: hasSel, run: () => b.copyPaths() }]
        const bgCmds = [
            { text: "New Folder", enabled: b.writable, run: () => b.newFolder() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { sep: true },
            { text: "Paste Item", enabled: b.writable && FileOps.canPaste, run: () => b.paste(false) },
            { sep: true },
            { text: "Sort By", sub: sortMenu },
            { text: "Show View Options", run: () => b.app.viewOptions(b.window) }]
        if (b.inTrash)
            bgCmds.push({ sep: true }, { text: "Empty Trash", enabled: FileOps.trashFull, run: () => b.app.confirmEmptyTrash() })
        if (kind === "share")   // no share sheet on Linux: the useful hand-offs for the selection
            return [{ text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
                    { text: "Open", enabled: hasSel, run: () => b.openSelection() },
                    { text: "Copy", enabled: hasSel, run: () => b.copySelection() },
                    { text: "Copy as Pathname", enabled: hasSel, run: () => b.copyPaths() }]
        if (kind === "tags") {   // toggles a Finder tag on every selected item (xattr user.xdg.tags)
            const urls = b.selectedTargets()
            const first = urls.length > 0 ? FileOps.tags(urls[0]) : []
            return menu.tagColors.map(t => ({ text: t[0], dot: t[1], checked: first.indexOf(t[0]) >= 0, enabled: hasSel && urls[0].startsWith("file:"),
                                              run: () => FileOps.setTag(urls, t[0], first.indexOf(t[0]) < 0) }))
        }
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
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutsideParent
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
                    width: 220; height: Tokens.settingsMenuItemHeight
                    Rectangle { visible: shover.hovered && menu.blink.lit; anchors.fill: parent; radius: 5; color: Tokens.accent }
                    SFSymbol {
                        visible: !!sit.modelData.checked
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        name: "checkmark"; pointSize: 10
                        color: shover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                    }
                    Text {
                        x: 22; width: parent.width - 30; anchors.verticalCenter: parent.verticalCenter
                        text: sit.modelData.text; font: Tokens.bodyFont; elide: Text.ElideRight
                        color: shover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                    }
                    HoverHandler { id: shover }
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
        Repeater {
            model: menu.entries
            Item {
                id: it
                required property var modelData
                readonly property bool ok: modelData.enabled !== false
                width: 220
                height: modelData.sep ? 11 : Tokens.settingsMenuItemHeight
                Rectangle {
                    visible: !!it.modelData.sep
                    anchors.centerIn: parent
                    width: parent.width - 20; height: 1
                    color: Tokens.separator
                }
                Rectangle {
                    visible: !it.modelData.sep && hover.hovered && it.ok && menu.blink.lit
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
                    color: hover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                }
                Text {
                    visible: !it.modelData.sep
                    x: it.modelData.dot ? 30 + Tokens.finderTagDot + 8 : 22; anchors.verticalCenter: parent.verticalCenter
                    text: it.modelData.text || ""
                    font: Tokens.bodyFont
                    color: !it.ok ? Tokens.labelTertiary : hover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                }
                SFSymbol {
                    visible: !!it.modelData.sub
                    anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                    name: "chevron.right"; pointSize: 9
                    color: !it.ok ? Tokens.labelTertiary : hover.hovered && menu.blink.lit ? "white" : Tokens.labelSecondary
                }
                HoverHandler {
                    id: hover; enabled: !it.modelData.sep
                    onHoveredChanged: {
                        if (!hovered || menu.blink.running) return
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
