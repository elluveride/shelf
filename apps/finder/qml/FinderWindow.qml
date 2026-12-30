import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// One Finder window (macOS 27 Golden Gate): frameless, edge-to-edge sidebar under the traffic lights, unified
// toolbar, optional tab bar (Cmd+T), the current tab's Browser (views + path/status bars). Ref: web/27
// 27-Golden-Gate-Finder-Home-Folder.png; tokens metrics.finder.* / color.finder.*.
Window {
    id: win
    required property var app
    property string startUrl
    property string startView
    property string startSelect

    width: Tokens.finderWindowWidth
    height: Tokens.finderWindowHeight
    minimumWidth: Tokens.finderMinWidth
    minimumHeight: Tokens.finderMinHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: browser ? browser.title : "Finder"

    property var tabs: []
    property int currentTab: 0
    readonly property var browser: tabs.length > currentTab ? tabs[currentTab] : null
    readonly property bool showTabBar: tabs.length > 1
    readonly property real sideWidth: FinderConfig.showSidebar ? Tokens.finderSidebarWidth : 0
    function endSearch() { toolbar.endSearch() }
    function saveSearch() { if (browser.search !== "") smartSheet.present() }
    function newSmartFolder() {   // a search first, which Save keeps
        browser.searchEverywhere = true
        if (browser.searching) saveSearch(); else toolbar.startSearch()
    }
    readonly property real contentTop: Tokens.finderToolbarHeight + (showTabBar ? Tokens.finderTabBarHeight : 0)

    property Component browserComponent: Component { Browser {} }

    function newTab(url, view, select) {
        const b = browserComponent.createObject(contentHolder.page, { window: win, app: win.app, startUrl: url || win.app.homeUrl,
                                                                 startView: view || "", startSelect: select || "" })
        tabs = tabs.concat([b])
        currentTab = tabs.length - 1
        return b
    }
    function closeTab(i) {
        if (tabs.length <= 1) {
            win.close()
            return
        }
        const b = tabs[i]
        tabs = tabs.filter((x, k) => k !== i)
        currentTab = Math.min(i < currentTab ? currentTab - 1 : currentTab, tabs.length - 1)
        b.destroy()
    }
    function moveTab(from, to) {
        const t = tabs.slice(), keep = tabs[currentTab]
        t.splice(to, 0, t.splice(from, 1)[0])
        tabs = t
        currentTab = t.indexOf(keep)
    }
    // a tab becomes a window of its own (dragged out of the bar, Window > Move Tab to New Window), with its history
    function tearOff(i) {
        if (tabs.length < 2) return
        const w = win.app.newWindow(tabs[i].location, tabs[i].view, "")
        w.adopt(tabs[i], w.browser)
        closeTab(i)
    }
    function adopt(from, b) {
        b.history = from.history
        b.historyIndex = from.historyIndex
        b.selection = from.selection
        b.anchorUrl = from.anchorUrl
        b.cursorUrl = from.cursorUrl
    }
    function mergeAll() {   // Window > Merge All Windows
        for (const w of win.app.windows.filter((x) => x !== win)) {
            for (const t of w.tabs) adopt(t, newTab(t.location, t.view, ""))
            w.close()
        }
    }
    onCurrentTabChanged: if (browser) browser.focusView()
    Component.onCompleted: newTab(startUrl, startView, startSelect)

    // ---- shortcuts (Cmd is Meta under Shelf's keyd layout; Ctrl works too)
    Shortcut { sequences: ["Meta+N", "Ctrl+N"]; onActivated: win.app.newWindow(browser.location.toString(), "", "") }
    Shortcut { sequences: ["Meta+T", "Ctrl+T"]; onActivated: win.newTab(browser.location.toString(), browser.view, "") }
    Shortcut { sequences: ["Meta+W", "Ctrl+W"]; onActivated: win.closeTab(win.currentTab) }
    Shortcut { sequences: ["Meta+Q", "Ctrl+Q"]; onActivated: Qt.quit() }
    Shortcut { sequences: ["Meta+1", "Ctrl+1"]; onActivated: browser.setView("icons") }
    Shortcut { sequences: ["Meta+2", "Ctrl+2"]; onActivated: browser.setView("list") }
    Shortcut { sequences: ["Meta+3", "Ctrl+3"]; onActivated: browser.setView("columns") }
    Shortcut { sequences: ["Meta+4", "Ctrl+4"]; onActivated: browser.setView("gallery") }
    Shortcut { sequences: ["Meta+[", "Alt+Left"]; onActivated: browser.back() }
    Shortcut { sequences: ["Meta+]", "Alt+Right"]; onActivated: browser.forward() }
    Shortcut { sequences: ["Meta+Up", "Alt+Up", "Ctrl+Home"]; onActivated: browser.up() }
    Shortcut { sequences: ["Meta+Down", "Alt+Down", "Meta+O", "Ctrl+O", "Ctrl+End"]; onActivated: browser.openSelection() }
    Shortcut { sequences: ["Meta+Shift+N", "Ctrl+Shift+N"]; onActivated: browser.newFolder() }
    Shortcut { sequences: ["Meta+Backspace", "Meta+Delete", "Ctrl+Backspace"]; onActivated: browser.trashSelection() }
    Shortcut { sequences: ["Meta+Shift+Backspace", "Meta+Shift+Delete", "Ctrl+Shift+Backspace"]; onActivated: win.app.confirmEmptyTrash() }
    Shortcut { sequences: ["Meta+C", "Ctrl+C"]; onActivated: browser.copySelection() }
    Shortcut { sequences: ["Meta+Alt+C", "Ctrl+Alt+C"]; onActivated: browser.copyPaths() }
    Shortcut { sequences: ["Meta+D", "Ctrl+D"]; onActivated: browser.duplicate() }
    Shortcut { sequences: ["Meta+Z", "Ctrl+Z"]; onActivated: FileOps.undo() }
    Shortcut { sequences: ["Meta+Shift+Z", "Ctrl+Shift+Z"]; onActivated: FileOps.redo() }
    Shortcut { sequences: ["Meta+Ctrl+S", "Ctrl+Alt+S"]; onActivated: FinderConfig.showSidebar = !FinderConfig.showSidebar }
    Shortcut { sequences: ["Meta+Alt+N", "Ctrl+Alt+N"]; onActivated: win.newSmartFolder() }
    Shortcut { sequences: ["Meta+?", "Ctrl+?", "Meta+Shift+/", "Ctrl+Shift+/"]; onActivated: win.app.help() }
    Shortcut { sequences: ["Meta+Y", "Ctrl+Y"]; onActivated: browser.quickLook() }
    Shortcut { sequences: ["Meta+J", "Ctrl+J"]; onActivated: win.app.viewOptions(win) }
    Shortcut { sequences: ["Meta+M", "Ctrl+M"]; onActivated: win.showMinimized() }
    Shortcut { sequences: ["Meta+V", "Ctrl+V"]; onActivated: browser.paste(false) }
    Shortcut { sequences: ["Meta+Alt+V", "Ctrl+Alt+V"]; onActivated: browser.paste(true) }
    Shortcut { sequences: ["Meta+A", "Ctrl+A"]; onActivated: browser.selectAll() }
    Shortcut { sequences: ["Meta+I", "Ctrl+I"]; onActivated: browser.getInfo() }
    Shortcut { sequences: ["Meta+Shift+G", "Ctrl+Shift+G", "Ctrl+L"]; onActivated: goTo.present() }
    Shortcut { sequences: ["Meta+K", "Ctrl+K"]; onActivated: connectSheet.present() }
    Shortcut { sequences: ["Meta+Shift+.", "Meta+>", "Ctrl+Shift+.", "Ctrl+>", "Ctrl+H"]; onActivated: FinderConfig.showHidden = !FinderConfig.showHidden }
    Shortcut { sequences: ["Meta+Alt+P", "Ctrl+Alt+P"]; onActivated: FinderConfig.showPathBar = !FinderConfig.showPathBar }
    Shortcut { sequences: ["Meta+/", "Ctrl+/"]; onActivated: FinderConfig.showStatusBar = !FinderConfig.showStatusBar }
    Shortcut { sequences: ["Meta+F", "Ctrl+F"]; onActivated: toolbar.startSearch() }
    Shortcut { sequences: ["Meta+Shift+H", "Ctrl+Shift+H"]; onActivated: browser.go(win.app.homeUrl) }
    Shortcut { sequences: ["Meta+Shift+D", "Ctrl+Shift+D"]; onActivated: browser.go("file://" + Places.folder("desktop")) }
    Shortcut { sequences: ["Meta+Shift+O", "Ctrl+Shift+O"]; onActivated: browser.go("file://" + Places.folder("documents")) }
    Shortcut { sequences: ["Meta+Alt+L", "Ctrl+Alt+L"]; onActivated: browser.go("file://" + Places.folder("downloads")) }
    Shortcut { sequences: ["Meta+Shift+A", "Ctrl+Shift+A"]; onActivated: browser.go("applications:/") }
    Shortcut { sequences: ["Meta+Shift+F", "Ctrl+Shift+F"]; onActivated: browser.go("recentlyused:/files") }
    Shortcut { sequences: ["Meta+Shift+K", "Ctrl+Shift+K"]; onActivated: if (Places.networkUrl !== "") browser.go(Places.networkUrl) }
    Shortcut { sequences: ["Meta+Shift+C", "Ctrl+Shift+C"]; onActivated: browser.go("file:///") }
    Shortcut { sequences: ["Meta+Shift+]", "Ctrl+Tab"]; onActivated: win.currentTab = (win.currentTab + 1) % win.tabs.length }
    Shortcut { sequences: ["Meta+Shift+[", "Ctrl+Shift+Tab"]; onActivated: win.currentTab = (win.currentTab + win.tabs.length - 1) % win.tabs.length }

    Shortcut { sequences: ["Meta+Ctrl+N"]; onActivated: browser.newFolderWith() }
    Shortcut { sequences: ["Meta+Ctrl+O"]; onActivated: browser.openInTab() }
    Shortcut { sequences: ["Meta+Ctrl+I"]; onActivated: browser.summaryInfo() }
    Shortcut { sequences: ["Meta+Ctrl+A"]; onActivated: browser.makeAlias() }
    Shortcut { sequences: ["Meta+Ctrl+0"]; onActivated: win.toggleGroups() }
    Shortcut { sequences: ["Meta+R", "Ctrl+R"]; onActivated: browser.showOriginal() }
    Shortcut { sequences: ["Meta+E", "Ctrl+E"]; onActivated: win.eject() }
    Shortcut { sequences: ["Meta+Alt+A", "Ctrl+Alt+A"]; onActivated: browser.selectOnly("") }
    Shortcut { sequences: ["Meta+Shift+P", "Ctrl+Shift+P"]; onActivated: FinderConfig.showPreview = !FinderConfig.showPreview }
    Shortcut { sequences: ["Meta+Alt+Backspace", "Meta+Alt+Delete"]; onActivated: browser.deleteNow() }

    function renameItems(b) { renameSheet.present(b) }
    property string lastGroup: "kind"
    function toggleGroups() {
        if (browser.groupBy !== "") lastGroup = browser.groupBy
        browser.setOption("groupBy", browser.groupBy !== "" ? "" : lastGroup)
    }
    // the volume that is selected, or that the window shows: its udi, "" = none that can be ejected
    function ejectable() {
        const at = browser ? browser.selectedUrls().concat([browser.location]) : []
        for (const v of Places.volumes)
            if (v.ejectable && v.url && at.some(u => u === v.url || u.startsWith(v.url.replace(/\/$/, "") + "/"))) return v.udi
        return ""
    }
    function eject() { const udi = ejectable(); if (udi !== "") Places.eject(udi) }

    // keyd's Cmd layer (keyd/base.conf) rewrites some Cmd chords before Qt sees them: Cmd+Up/Down arrive as
    // Ctrl+Home/End (bound above), Cmd+Backspace as Shift+Home then Backspace (its "delete to line start" macro) and
    // Cmd+Delete as Shift+End then Delete. Text fields still take those as editing keys (they accept the
    // ShortcutOverride first); in the file views a Shift+Home/End that is followed at once by Backspace/Delete is
    // the macro, i.e. Move to Trash. A real Shift+Home/End extends the selection once the macro window has passed.
    Shortcut { sequence: "Shift+Home"; onActivated: keydMacro.begin("home") }
    Shortcut { sequence: "Shift+End"; onActivated: keydMacro.begin("end") }
    Shortcut { sequence: "Backspace"; onActivated: keydMacro.finish("home") }
    Shortcut { sequence: "Delete"; onActivated: keydMacro.finish("end") }
    Timer {
        id: keydMacro
        interval: 60   // keyd sends the macro's keys back to back; a person can't follow Shift+Home that fast
        property string pending: ""
        function begin(k) { pending = k; restart() }
        function finish(k) {
            if (!running || pending !== k) return
            stop()
            pending = ""
            browser.trashSelection()
        }
        onTriggered: {
            const m = browser.activeModel
            if (m && m.count > 0) browser.selectRow(pending === "home" ? 0 : m.count - 1, Qt.ShiftModifier)
            pending = ""
        }
    }

    // Menu bar commands (Main.qml builds the menus; MenuExport sends the clicks here). "name" or "name:arg".
    function run(cmd) {
        const i = cmd.indexOf(":")
        const c = i < 0 ? cmd : cmd.slice(0, i), arg = i < 0 ? "" : cmd.slice(i + 1)
        const b = browser
        switch (c) {
        case "newWindow": app.newWindow(b.location, "", ""); break
        case "newTab": newTab(b.location, b.view, ""); break
        case "newFolder": b.newFolder(); break
        case "open": b.openSelection(); break
        case "openWith": b.openWith(arg); break
        case "closeTab": closeTab(currentTab); break
        case "closeWindow": win.close(); break
        case "getInfo": b.getInfo(); break
        case "rename": b.startRename(); break
        case "compress": b.compress(); break
        case "duplicate": b.duplicate(); break
        case "quickLook": b.quickLook(); break
        case "trash": b.trashSelection(); break
        case "putBack": b.putBack(); break
        case "emptyTrash": app.confirmEmptyTrash(); break
        case "find": toolbar.startSearch(); break
        case "undo": FileOps.undo(); break
        case "redo": FileOps.redo(); break
        case "sidebar": FinderConfig.showSidebar = !FinderConfig.showSidebar; break
        case "smartFolder": newSmartFolder(); break
        case "cleanUp": b.cleanUp(); break
        case "cleanUpBy": b.cleanUpBy(arg); break
        case "copy": b.copySelection(); break
        case "copyPaths": b.copyPaths(); break
        case "paste": b.paste(false); break
        case "moveHere": b.paste(true); break
        case "selectAll": b.selectAll(); break
        case "view": b.setView(arg); break
        case "sort": b.setSort(arg); break
        case "group": b.setOption("groupBy", arg); break
        case "useGroups": toggleGroups(); break
        case "folderWith": b.newFolderWith(); break
        case "openInTab": b.openInTab(); break
        case "summaryInfo": b.summaryInfo(); break
        case "alias": b.makeAlias(); break
        case "original": b.showOriginal(); break
        case "deleteNow": b.deleteNow(); break
        case "eject": eject(); break
        case "tag": b.invertTag(arg); break
        case "selectNone": b.selectOnly(""); break
        case "preview": FinderConfig.showPreview = !FinderConfig.showPreview; break
        case "clearRecents": FinderConfig.clearRecentFolders(); break
        case "pathBar": FinderConfig.showPathBar = !FinderConfig.showPathBar; break
        case "statusBar": FinderConfig.showStatusBar = !FinderConfig.showStatusBar; break
        case "hidden": FinderConfig.showHidden = !FinderConfig.showHidden; break
        case "viewOptions": app.viewOptions(win); break
        case "back": b.back(); break
        case "forward": b.forward(); break
        case "up": b.up(); break
        case "go": b.go(arg); break
        case "goTo": goTo.present(); break
        case "connect": connectSheet.present(); break
        case "minimize": win.showMinimized(); break
        case "zoom": win.visibility === Window.Maximized ? win.showNormal() : win.showMaximized(); break
        case "nextTab": currentTab = (currentTab + 1) % tabs.length; break
        case "tearOff": tearOff(currentTab); break
        case "mergeAll": mergeAll(); break
        case "prevTab": currentTab = (currentTab + tabs.length - 1) % tabs.length; break
        case "tab": currentTab = Math.min(tabs.length - 1, parseInt(arg)); break
        }
    }

    Rectangle {
        id: body
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.finderContent

        Sidebar {
            id: sidebar
            window: win
            visible: FinderConfig.showSidebar
            width: Tokens.finderSidebarWidth
            height: parent.height
        }
        SwipePages {   // two fingers sideways
            id: contentHolder
            canGoBack: !!win.browser && win.browser.canGoBack
            canGoForward: !!win.browser && win.browser.canGoForward
            onBack: win.browser.back()
            onForward: win.browser.forward()
            x: win.sideWidth
            y: win.contentTop
            width: parent.width - x
            height: parent.height - y
            clip: true
        }
        TabBar {
            visible: win.showTabBar
            window: win
            x: win.sideWidth
            y: Tokens.finderToolbarHeight
            width: parent.width - x
        }
        Toolbar {
            id: toolbar
            window: win
            x: win.sideWidth
            width: parent.width - x
        }
        TrafficLights {   // the sidebar has its own
            visible: !FinderConfig.showSidebar
            x: Tokens.finderTrafficCenter - Tokens.trafficLightFirstCenterX
            y: Tokens.finderTrafficCenter - Tokens.trafficLightDiameter / 2
            active: win.active
            onCloseClicked: win.close()
            onMinimizeClicked: win.showMinimized()
            onZoomClicked: (option) => option ? (win.visibility === Window.Maximized ? win.showNormal() : win.showMaximized())
                                              : (win.visibility === Window.FullScreen ? win.showNormal() : win.showFullScreen())
        }
        SmartFolderSheet {
            id: smartSheet
            window: win
            anchors.fill: parent
        }
        GoToFolder {
            id: goTo
            window: win
            anchors.fill: parent
        }
        RenameItems {
            id: renameSheet
            window: win
            anchors.fill: parent
        }
        ConnectServer {
            id: connectSheet
            window: win
            anchors.fill: parent
        }
        // hairline outline, like every Golden Gate window
        Rectangle {
            anchors.fill: parent
            radius: Tokens.windowRadius
            color: "transparent"
            border.width: 1
            border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
        }
        // resize edges (the window is frameless)
        Repeater {
            model: [
                { e: Qt.LeftEdge, x: 0, y: 8, w: 4, h: -16, c: Qt.SizeHorCursor },
                { e: Qt.RightEdge, x: -4, y: 8, w: 4, h: -16, c: Qt.SizeHorCursor },
                { e: Qt.BottomEdge, x: 8, y: -4, w: -16, h: 4, c: Qt.SizeVerCursor },
                { e: Qt.TopEdge, x: 8, y: 0, w: -16, h: 3, c: Qt.SizeVerCursor },
                { e: Qt.BottomEdge | Qt.RightEdge, x: -8, y: -8, w: 8, h: 8, c: Qt.SizeFDiagCursor },
                { e: Qt.BottomEdge | Qt.LeftEdge, x: 0, y: -8, w: 8, h: 8, c: Qt.SizeBDiagCursor }
            ]
            MouseArea {
                required property var modelData
                x: modelData.x < 0 ? body.width + modelData.x : modelData.x
                y: modelData.y < 0 ? body.height + modelData.y : modelData.y
                width: modelData.w <= 0 ? body.width + modelData.w : modelData.w
                height: modelData.h <= 0 ? body.height + modelData.h : modelData.h
                cursorShape: modelData.c
                onPressed: win.startSystemResize(modelData.e)
            }
        }
    }
}
