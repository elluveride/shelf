import QtQuick
import QtQuick.Window
import QtCore
import ShelfKit
import ShelfShell
import "Menus.js" as Menus
import "../desktop/Widgets.js" as W

// Open menu (IDEA.md 5.1): a full-screen overlay below the menu bar (outside clicks, keyboard) holding a stack of
// cascading panels. "shelf-dropdown" is a tiled glass scope, so every panel gets its own rounded glass.
// Items come from the app's exported DBusMenu (AppMenu) or the static fallbacks in Menus.js; both use one shape:
// { id?, dbus?, text, shortcut, disabled, separator, submenu, checked, action?, children?, search? }.
Window {
    id: pop
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-dropdown"
    visible: false
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft   // the system's language is written right to left
    LayoutMirroring.enabled: mirrored
    LayoutMirroring.childrenInherit: true
    readonly property string menu: ShellState.openMenu
    property var panels: []   // [{ items, x, y, current }]

    Component.onCompleted: {
        LayerShell.configure(pop, "shelf-dropdown", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => motion.shown)
    }
    // macOS 27 menus are there at once and gone at once (Esc, a click beside them, another title). Only choosing an item
    // takes time: its highlight blinks, then the menu fades (SPEC-desktop-motion.md 2). The panels stay for that fade.
    PanelMotion {
        id: motion
        window: pop
        target: stack
        open: pop.menu !== ""
        inRole: "menuIn"
        outRole: pop.chosen ? "menuOut" : "menuDismiss"
        outCurve: "ballisticUp"
        scaleFrom: 1
        onShownChanged: if (!shown) pop.panels = []
    }
    // Popup coordinates are relative to this surface, which starts below the menu bar.
    onMenuChanged: {
        blink.stop()   // closed or swapped meanwhile: nothing was chosen
        if (menu !== "") { chosen = false; blink.ready(); typing.forget(); aim.reset(); opened = Date.now(); over = WindowTracker.frontWindowId() }
        build()
    }
    // An app's menu acts on the window it was opened over. That one can go (it crashes, it was closing) while the menu is
    // open or the chosen item blinks, and "Close Window" or item 12 of its menu would then reach whatever is in front now.
    property string over: ""
    readonly property bool ofTheApp: menu !== "" && menu !== "apple" && menu !== "users" && menu !== "input" && menu !== "context" && !statusMenu
    Connections {
        target: WindowTracker
        function onActiveChanged() { if (pop.ofTheApp && WindowTracker.frontWindowId() !== pop.over) ShellState.openMenu = "" }
    }
    property bool chosen: false      // closing because an item was chosen
    MenuBlink { id: blink }
    MenuTyping { id: typing }
    // on the way to an open submenu the rows in between leave it alone (MenuAim.qml)
    property var waiting: null       // the row the pointer is on meanwhile: hover()'s arguments
    MenuAim { id: aim; onSettled: { const w = pop.waiting; pop.waiting = null; if (w && w[0] < pop.panels.length && w[3]) pop.openSub(w[0], w[1], w[2], w[3]) } }
    function hover(level, i, rowY, panelItem, x, y) {
        if (blink.running || level >= panels.length) return
        const sub = panels.length > level + 1 ? stack.children[level + 1] : null, here = panels[level].current === i
        const heading = sub && aim.heading(panelItem.x + x, panelItem.y + y, sub)
        if (here) {
            waiting = null
            if (sub && panels[level + 1].current >= 0) setCurrent(level + 1, -1)   // back from it: it stays, nothing in it is selected
            return
        }
        if (heading) { waiting = [level, i, rowY, panelItem]; return }
        waiting = null
        openSub(level, i, rowY, panelItem)
    }
    // Press, drag, release: the button went down on the menu's title or on what the menu is about, and until it is let go every
    // move goes to that surface. It hands them on (ShellState.dragMenu, in screen coordinates).
    property double opened: 0
    property bool dragged: false
    function panelAt(x, y) {
        for (let l = panels.length - 1; l >= 0; --l) {
            const p = stack.children[l]
            if (p && x >= p.x && x < p.x + p.width && y >= p.y && y < p.y + p.height) return l
        }
        return -1
    }
    Connections {
        target: ShellState
        function onMenuDragged(x, y, released) {
            if (pop.menu === "" || !pop.panels.length) return
            y -= Tokens.menuBarHeight
            const l = pop.panelAt(x, y), p = l >= 0 ? stack.children[l] : null
            const i = p ? p.rowAt(x - p.x, y - p.y) : -1
            for (let k = 0; k < pop.panels.length; ++k) stack.children[k].dragOver(released || k !== l ? -1 : x - p.x, y - (p ? p.y : 0))
            if (!released) {
                pop.dragged = pop.dragged || l >= 0
                if (i >= 0) p.point(i, x - p.x, y - p.y)
                else if (l < 0 && !(pop.waiting && aim.toward) && pop.panels[pop.panels.length - 1].current >= 0) pop.setCurrent(pop.panels.length - 1, -1)
                return
            }
            // that only opened it; a context menu opens under the pointer, where a hand is never quite still
            const click = (!pop.dragged || pop.menu === "context") && Date.now() - pop.opened < Tokens.menuDragMs
            pop.dragged = false
            if (click) return
            if (i >= 0) { if (!pop.panels[l].items[i].submenu) pop.activate(l, i) }
            else if (l < 0) ShellState.openMenu = ""
        }
    }
    function build() {
        if (menu === "") return   // keep the panels for the fade-out (cleared once it is hidden)
        keys.forceActiveFocus()   // Help's search field had it (and takes it again when Help is the menu that opens)
        option = ShellState.optionHeld()
        if (ShellState.menuBarFocused) panels = []   // Ctrl+F2: only the title is selected yet
        else if (menu === "context")
            panels = [{ items: ShellState.contextItems, x: ShellState.contextPos.x, current: -1,
                        y: ShellState.contextPos.y - Tokens.menuBarHeight, up: ShellState.contextUp,
                        side: ShellState.contextSide }]
        else {
            const rows = rootItems(menu)
            // another app's menu that isn't on the bus yet: nothing to draw until it arrives, and not for long
            // (asks `menu`: the statusMenu binding is a step behind here)
            const late = menu.startsWith("status:") && !rows.length
            panels = late ? [] : [rootPanel(rows)]
            if (late) lateMenu.restart()
        }
    }
    // a panel's x is its left edge, mirrored its right one
    function rootX() { return Math.round(mirrored ? ShellState.menuX + Tokens.menuLeftOfTitle : ShellState.menuX - Tokens.menuLeftOfTitle) }
    function rootPanel(rows) { return { items: rows, x: rootX(), y: Tokens.menuTop - Tokens.menuBarHeight, current: -1 } }
    Timer { id: lateMenu; interval: Tokens.menuBarLateMenuMs; onTriggered: if (pop.statusMenu && !pop.panels.length) ShellState.openMenu = "" }
    Connections {
        target: StatusItems
        function onMenuArrived() {
            if (!pop.statusMenu || pop.panels.length) return
            const rows = StatusItems.menuItems(0)
            if (rows.length) pop.panels = [pop.rootPanel(rows)]
        }
    }
    onVisibleChanged: if (visible) keys.forceActiveFocus()
    // Option turns some items into others while it is held (Quit: Force Quit), as `alt: { text, action }`
    property bool option: false
    onActiveChanged: option = active && ShellState.optionHeld()
    // A keyboard/D-Bus open sets menuX from MenuTitle.onOpenChanged, i.e. after onMenuChanged built the panel.
    Connections {
        target: ShellState
        function onMenuBarFocusedChanged() { if (pop.menu !== "") pop.build() }
        function onMenuXChanged() {
            if (pop.menu === "" || pop.menu === "context" || !pop.panels.length) return
            const ps = pop.panels.slice()
            ps[0] = Object.assign({}, ps[0], { x: rootX() })
            pop.panels = ps
        }
    }

    readonly property bool statusMenu: menu.startsWith("status:")   // another app's menu bar extra (StatusItems)
    function rootItems(m) {
        if (m.startsWith("status:")) return StatusItems.openMenu(m.slice(7))
        if (m.startsWith("fold:"))   // the menus that don't fit in the bar (MenuBar.qml foldTitle)
            return JSON.parse(m.slice(5)).map((t) => ({ text: t.label, submenu: true, menu: t.menu }))
        if (m.startsWith("dbus:")) {
            const id = parseInt(m.slice(5))
            const top = AppMenu.topLevel.find((t) => t.id === id)
            const its = AppMenu.items(id)
            // every app's Edit menu gets Write with Jarvis and Emoji & Symbols (the app's own items first)
            return Menus.withAlternates(top && String(top.text).replace(/&/g, "") === "Edit" ? Menus.withEditItems(its) : its, WindowTracker.activeMenuKind)
        }
        if (m === "apple" || m === "users") UserSwitch.refresh()
        if (m === "users") return Menus.usersMenu(UserSwitch.users)
        if (m === "input") return Menus.inputMenu(InputSources.sources)
        return Menus.withAlternates(Menus.items(m, ShellState.activeApp, ShellState.userName, m === "apple" ? recentNow() : null,
                                    WindowTracker.activeMenuKind, Media.music, UserSwitch.available, MusicLink.state, MusicLink.mini,
                                    { sortBy: DesktopFiles.sortBy, sorts: W.sorts, windows: WindowTracker.windowsOf("org.shelf.finder") }), WindowTracker.activeMenuKind)
    }
    // Apple menu > Recent Items, read when the menu opens (Settings > Menu Bar sets how many of each)
    function recentNow() {
        const n = ShellSettings.recentItemsCount
        const apps = []
        for (const id of RecentItems.applications(n)) {
            const a = AppsModel.get(id)
            if (a && a.name) apps.push({ appId: id, name: a.name, icon: a.icon || id })
        }
        return { apps: apps, docs: RecentItems.documents(n).map((d) => Object.assign({ docIcon: AssetPaths.docIconName(d.name, d.mimeType) }, d)) }
    }
    function childItems(it) {
        if (it.services) return Menus.services(ClipboardHistory.selectedText())
        return it.menu ? rootItems(it.menu) : !it.dbus ? (it.children || []) : statusMenu ? StatusItems.menuItems(it.id) : AppMenu.items(it.id)
    }

    function syncBlur() {
        const rects = []
        for (let i = 0; i < stack.children.length; ++i) {
            const p = stack.children[i]
            if (p.isTile && p.visible) rects.push(Qt.rect(p.x, p.y, p.width, p.height))
        }
        // no panel (Ctrl+F2 on a title): one pixel, because a Shelf surface without a region is glass all over
        LayerShell.setBlurRects(pop, rects.length ? rects : [Qt.rect(0, 0, 1, 1)])
    }
    function setCurrent(level, i) {
        if (blink.running) return
        const ps = panels.slice(0, level + 1)
        ps[level] = Object.assign({}, ps[level], { current: i })
        panels = ps
    }
    function openSub(level, i, rowY, panelItem) {
        if (blink.running) return
        const it = panels[level].items[i]
        const ps = panels.slice(0, level + 1)
        ps[level] = Object.assign({}, ps[level], { current: i })
        if (it && it.submenu && !it.disabled) {
            const kids = childItems(it)
            if (kids.length) {
                // flipX: where its other edge goes when there is no room on that side (the width is known once it exists)
                const right = panelItem.x + panelItem.width - 4, left = panelItem.x + 4
                ps.push({ items: kids, x: mirrored ? left : right, flipX: mirrored ? right : left, y: panelItem.y + rowY - Tokens.menuPadding, current: -1 })
            }
        }
        panels = ps
    }
    function activate(level, i) {
        if (level < 0 || menu === "") return   // "": it is fading out, and an item of it has been chosen already
        const shown = panels[level].items[i]
        if (!shown || shown.separator || shown.disabled || shown.search || shown.submenu) return
        const it = option && shown.alt ? Object.assign({}, shown, shown.alt) : shown
        if (blink.running) return
        setCurrent(level, i)
        const status = statusMenu
        blink.choose(() => { chosen = true; ShellState.openMenu = ""; perform(it, status) })
    }
    function perform(it, status) {
        if (it.dbus) { if (status) StatusItems.activateMenu(it.id); else AppMenu.activate(it.id); return }
        if (!it.action) return
        const arg = it.action.slice(it.action.indexOf(":") + 1)
        if (it.action.startsWith("stack:")) {   // stack:<id>:<sort|display|view|open>:<value>
            const f = it.action.split(":")
            ShellState.stackAction(f[1], f[2], f[3] || "")
        }
        else if (it.action.startsWith("open:"))   // Go menu locations: "~/Documents", "file:///", "remote:/", ...
            ShellState.openLocation(arg.startsWith("~") ? "file://" + StandardPaths.writableLocation(StandardPaths.HomeLocation)
                                                       .toString().replace(/^file:\/\//, "") + arg.slice(1) : arg)
        else if (it.action === "emoji") EmojiPicker.Show()
        else if (it.action === "finder-help") AppsModel.launch("org.shelf.finder", ["--show-help"])
        else if (it.action.startsWith("apps-view:")) ShellSettings.appsView = arg
        else if (it.action === "jarvis:write") ShellState.WriteWithJarvis("")
        else if (it.action === "service:write") ShellState.WriteWithJarvis(it.selection)
        else if (it.action === "service:ask") { Jarvis.openCard(); ShellState.ShowSpotlight(it.selection) }   // Return sends it
        else if (it.action === "service:spotlight") ShellState.ShowSpotlight(it.selection)
        else if (it.action === "service:open") Qt.openUrlExternally(it.selection)
        else if (it.action === "trash:open") ShellState.openTrash()
        else if (it.action === "trash:empty") ShellState.emptyTrash()
        else if (it.action.startsWith("widget-size:")) {   // widget-size:<uid>:<size>
            const f = it.action.split(":")
            WidgetsModel.resize(parseInt(f[1]), f[2])
        }
        else if (it.action.startsWith("widget-edit:")) {   // widget-edit:<uid>:<x>:<y>
            const f = it.action.split(":")
            WidgetsModel.configure(parseInt(f[1]), parseFloat(f[2]), parseFloat(f[3]))
        }
        else if (it.action.startsWith("widget-remove:")) WidgetsModel.requestRemove(parseInt(arg))
        else if (it.action.startsWith("widgets-edit:")) WidgetsModel.openEditor(arg)
        else if (it.action.startsWith("music:")) Media.musicCommand(arg)
        else if (it.action.startsWith("music-page:")) { WindowTracker.refocusActive(); MusicLink.page(arg) }   // a search field needs the keyboard
        else if (it.action.startsWith("music-repeat:")) MusicLink.setRepeat(arg)
        else if (it.action.startsWith("music-shuffle:")) MusicLink.setShuffle(arg === "on")
        else if (it.action.startsWith("music-app:")) MusicLink.app(arg)
        else if (it.action === "music-mini") MusicLink.miniRequested()
        else if (it.action === "music-show") MusicLink.showRequested()
        else if (it.action === "music-close") {   // the player's window goes and the music stays; the lyrics settings just close
            if (WindowTracker.activeTitle === "Music" || ShellSettings.musicService === "spotify") MusicLink.requestClose(); else WindowTracker.closeActive()
        }
        else if (it.action === "music-quit") WindowTracker.closeApp(WindowTracker.activeAppId)
        else if (it.action === "music-lyrics") AppsModel.launch("org.shelf.music", ["--lyrics"])
        else if (it.action.startsWith("launch:")) { AppsModel.launch(arg); ShellState.appsOpen = false }
        else if (it.action.startsWith("settings:")) AppsModel.launch("org.shelf.settings", ["--pane", arg])
        else if (it.action.startsWith("desk:")) DesktopFiles.menuAction(arg)   // the desktop's icons
        else if (it.action.startsWith("openfile:")) Qt.openUrlExternally(arg)   // Recent Items documents
        else if (it.action === "recent:clear") RecentItems.clear()
        else if (it.action.startsWith("login-on:")) AppsModel.setOpenAtLogin(arg, true)
        else if (it.action.startsWith("login-off:")) AppsModel.setOpenAtLogin(arg, false)
        else if (it.action.startsWith("reveal-app:")) { ShellState.revealFile("file://" + AppsModel.desktopFilePath(arg)); ShellState.appsOpen = false }
        // a screenshot's floating thumbnail. Ask Jarvis opens the Jarvis app with the picture attached: nothing is sent
        // before the question is sent there
        else if (it.action.startsWith("ask-file:")) {
            AppsModel.launch("org.shelf.jarvis", ["--ask-files", arg])
            ShellState.thumbnailUsed()
        }
        else if (it.action.startsWith("reveal-file:")) { ShellState.revealFile(arg); ShellState.thumbnailUsed() }
        else if (it.action.startsWith("thumb-markup:")) {
            if (!AppsModel.launch("org.shelf.preview", ["--markup", arg])) Qt.openUrlExternally(arg)
            ShellState.thumbnailUsed()
        }
        else if (it.action.startsWith("uninstall:")) {
            const a = AppsModel.get(arg)
            AppRemover.ask(arg, a.name, a.icon, AppsModel.desktopFilePath(arg), WindowTracker.windowsOf(arg).length > 0)
        }
        else if (it.action.startsWith("dock-menu:")) {   // dock-menu:<app>:<id>
            const f = arg.split(":")
            LauncherEntries.chooseMenu(f[0], f.slice(1).join(":"))
        }
        else if (it.action.startsWith("pin:")) ShellSettings.pin(arg)
        else if (it.action.startsWith("unpin:")) ShellSettings.unpin(arg)
        else if (it.action.startsWith("quit-app:")) WindowTracker.closeApp(arg)
        else if (it.action.startsWith("force-quit-app:")) WindowTracker.forceQuitApp(arg)
        else if (it.action.startsWith("hide-others-of:")) WindowTracker.hideOthers(arg)
        else if (it.action.startsWith("hide-app:")) WindowTracker.hideApp(arg)
        else if (it.action.startsWith("activate-app:")) WindowTracker.activateApp(arg)
        else if (it.action.startsWith("activate-window:")) WindowTracker.activateWindow(arg)
        else if (it.action === "quit" || it.action === "close-window") WindowTracker.closeActive()
        else if (it.action === "hide") WindowTracker.hideApp(WindowTracker.activeAppId)
        else if (it.action === "hide-others") WindowTracker.hideOthers(WindowTracker.activeAppId)
        else if (it.action === "show-all") WindowTracker.showAll()
        else if (it.action === "minimize") WindowTracker.minimizeActive()
        else if (it.action === "close-all") WindowTracker.closeAllOfActive()
        else if (it.action === "minimize-all") WindowTracker.minimizeAllOfActive()
        else if (it.action === "system-info") AppsModel.launch("org.shelf.settings", ["--pane", "general/about"])
        else if (it.action === "forcequit") ShellState.showForceQuit()
        else if (it.action.startsWith("key:"))   // Shelf Terminal takes Cmd as Meta (keyd passes it through there)
            ShellState.sendKeys(WindowTracker.activeAppId === "org.shelf.terminal" ? arg.replace(/^ctrl\+/, "meta+") : arg)
        else if (it.action === "fullscreen") WindowTracker.toggleActiveState("fullscreen")
        else if (it.action === "zoom") WindowTracker.toggleActiveState("maximized")
        else if (it.action.startsWith("input:")) InputSources.select(parseInt(arg))
        else if (it.action === "emoji") ShellState.emojiRequested()
        else if (it.action === "keyboard-settings") AppsModel.launch("org.shelf.settings", ["--pane", "keyboard"])
        else if (it.action === "users-settings") AppsModel.launch("org.shelf.settings", ["--pane", "users"])
        else if (it.action === "about") AppsModel.launch("org.shelf.settings", ["--pane", "general/about"])
        else if (it.action === "about-app") {
            const id = WindowTracker.activeAppId   // "" = the desktop, i.e. Finder
            const a = id === "" ? AppsModel.get("org.shelf.finder") : AppsModel.windowApp(id)
            AppInfo.show(id, AppsModel.desktopFileForAppId(id), ShellState.activeApp, a.icon || id)
        }
        else if (["lock", "switch-user", "sleep", "restart", "shutdown", "logout"].indexOf(it.action) >= 0) ShellState.sessionAction(it.action)
        else console.info("menu action not wired yet:", it.action)  // session actions land with startshelf
    }
    function step(d) {
        const level = panels.length - 1
        if (level < 0) return
        const items = panels[level].items
        for (let n = 0, i = panels[level].current < 0 && d < 0 ? 0 : panels[level].current; n < items.length; ++n) {   // Up first: the last item
            i = (i + d + items.length) % items.length
            if (!items[i].separator && !items[i].disabled && !items[i].search) { setCurrent(level, i); return }
        }
    }

    // Down, Up, Return or Space on a title reached with Ctrl+F2: its menu opens with the first item selected
    function openFocused() { ShellState.menuBarFocused = false; if (menu !== "") step(1) }
    function choose() {
        if (ShellState.menuBarFocused) { openFocused(); return }
        const level = panels.length - 1
        if (level < 0) return
        const cur = panels[level].current, it = panels[level].items[cur], p = stack.children[level]
        if (it && it.submenu) { openSub(level, cur, p.rowY(cur), p); step(1) }
        else activate(level, cur)
    }
    // typing selects by name; Home and End go to the ends
    function names(level) { return panels[level].items.map((it) => it.separator || it.disabled || it.search ? "" : String((option && it.alt ? it.alt.text : it.text) || "").replace(/&/g, "")) }
    function jump(letter) {
        const level = panels.length - 1
        if (level < 0 || blink.running) return false
        const i = typing.find(letter, names(level), panels[level].current)
        if (i >= 0) setCurrent(level, i)
        return true
    }
    function toEnd(d) { if (panels.length && !blink.running) { setCurrent(panels.length - 1, -1); step(d) } }

    MouseArea { anchors.fill: parent; onPressed: ShellState.openMenu = "" }

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: ShellState.openMenu = ""   // the whole menu, as on macOS; Left closes just a submenu
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Alt) pop.option = true
            else if (e.key === Qt.Key_Home || e.key === Qt.Key_PageUp) { pop.toEnd(1); e.accepted = true }
            else if (e.key === Qt.Key_End || e.key === Qt.Key_PageDown) { pop.toEnd(-1); e.accepted = true }
            else if (/^[^\s\x00-\x1f]$/.test(e.text) && !(e.modifiers & (Qt.ControlModifier | Qt.MetaModifier))) e.accepted = pop.jump(e.text.toLowerCase())
        }
        Keys.onReleased: (e) => { if (e.key === Qt.Key_Alt) pop.option = false }
        Keys.onUpPressed: ShellState.menuBarFocused ? pop.openFocused() : pop.step(-1)
        Keys.onDownPressed: ShellState.menuBarFocused ? pop.openFocused() : pop.step(1)
        Keys.onSpacePressed: if (pop.panels.length && typing.wantsSpace(pop.names(pop.panels.length - 1))) pop.jump(" "); else pop.choose()
        Keys.onLeftPressed: pop.mirrored ? deeper() : back()
        Keys.onRightPressed: pop.mirrored ? back() : deeper()
        function back() {
            if (pop.panels.length > 1) pop.panels = pop.panels.slice(0, -1)
            else ShellState.menuStep(-1)
        }
        function deeper() {
            const level = pop.panels.length - 1
            const it = level >= 0 ? pop.panels[level].items[pop.panels[level].current] : null
            if (it && it.submenu && !it.disabled) pop.choose()
            else ShellState.menuStep(1)
        }
        Keys.onReturnPressed: pop.choose()
        Keys.onEnterPressed: pop.choose()
    }

    Item {
        id: stack
        anchors.fill: parent
        Repeater {
            model: pop.panels.length
            delegate: MenuPanel {
                id: mp
                required property int index
                level: index
                panelData: pop.panels[index]
                option: pop.option
                highlight: blink.lit
                onStepRequested: (d) => pop.step(d)
                readonly property real want: pop.mirrored ? panelData.x - width : panelData.x
                readonly property bool flipped: panelData.flipX !== undefined && (pop.mirrored ? want < 6 : want + width > pop.width - 6)
                readonly property string side: index === 0 ? (panelData.side || "") : ""
                x: Math.max(6, Math.min(flipped ? panelData.flipX - (pop.mirrored ? 0 : width) : side === "left" ? panelData.x - width : side === "right" ? panelData.x
                                        : panelData.up && index === 0 ? panelData.x - width / 2 : want, pop.width - width - 6))
                y: Math.max(0, Math.min(side !== "" ? panelData.y - height / 2
                                        : panelData.up && index === 0 ? panelData.y - height : panelData.y, pop.height - height - 6))
                maxHeight: index === 0 && !panelData.up && side === "" && pop.menu !== "context" ? pop.height - panelData.y - 6 : pop.height - 12
                onHovered: (i, rowY, x, y) => pop.hover(mp.level, i, rowY, mp, x, y)
                onClicked: (i) => pop.activate(mp.level, i)
                onGeometryChanged: Qt.callLater(pop.syncBlur)
                Component.onCompleted: Qt.callLater(pop.syncBlur)
                Component.onDestruction: Qt.callLater(pop.syncBlur)
            }
        }
    }
}
