import QtQuick
import ShelfKit
import ShelfFinder
import ShelfFinderMenu

// Finder (IDEA.md 6.1): the app object. Owns the windows (Cmd+N, D-Bus Open/ShowItem from the shell) and binds
// ShelfKit's Tokens to Shelf's appearance settings (same shell.conf the shell writes, watched live).
QtObject {
    id: app
    property var windows: []
    readonly property string homeUrl: "file://" + Places.home

    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    property Binding motionBinding: Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    property Binding iconBinding: Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconStyle === "dark-always" || (ShellSettings.iconStyle === "dark-auto" && ShellSettings.darkNow)
    }
    property Binding accentBinding: Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    property Binding contrastBinding: Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }
    property Binding clearBinding: Binding { target: Tokens; property: "reduceTransparency"; value: ShellSettings.reduceTransparency || ShellSettings.increaseContrast }
    property Binding shapeBinding: Binding { target: Tokens; property: "differentiateWithoutColor"; value: ShellSettings.differentiateWithoutColor }
    property Binding highlightBinding: Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }

    property Component windowComponent: Component { FinderWindow {} }
    property Component infoComponent: Component { GetInfoWindow {} }
    property Component multiInfoComponent: Component { MultiInfoWindow {} }
    readonly property var sortKeys: [["name", "Name"], ["kind", "Kind"], ["modified", "Date Modified"], ["created", "Date Created"], ["size", "Size"], ["tags", "Tags"]]
    property Component alertComponent: Component { EmptyTrashAlert {} }
    property Component helpComponent: Component { HelpWindow {} }
    property var helpWindow: null
    function help() {
        if (!helpWindow) {
            helpWindow = helpComponent.createObject(null, {})
            helpWindow.closing.connect(() => { const h = helpWindow; helpWindow = null; h.destroy(1) })
            Shadow.attach(helpWindow)
            helpWindow.show()
        }
        helpWindow.raise()
        helpWindow.requestActivate()
    }
    property Component optionsComponent: Component { ViewOptions {} }
    property var activeWindow: null   // the Finder window the menu bar acts on (the last one that was active)

    function newWindow(url, view, select) {
        FileOps.stay()
        const w = windowComponent.createObject(null, { app: app, startUrl: url || homeUrl, startView: view || "",
                                                       startSelect: select || "" })
        windows = windows.concat([w])
        w.closing.connect(() => {
            windows = windows.filter(x => x !== w)
            if (activeWindow === w) activeWindow = windows.length ? windows[windows.length - 1] : null
            w.destroy(1)
        })
        w.activeChanged.connect(() => { if (w.active) app.activeWindow = w })
        activeWindow = w
        Shadow.attach(w)
        MenuExport.attach(w)
        w.show()
        w.raise()
        w.requestActivate()
        return w
    }
    // D-Bus Open: an empty URL raises the frontmost window (Dock click on a running Finder), else a new window
    function open(url, view) {
        url = String(url || "")
        view = String(view || "")
        if (url === "" && windows.length > 0) {
            const w = windows[windows.length - 1]
            w.show(); w.raise(); w.requestActivate()
            return
        }
        newWindow(url, view, "")
    }
    // "Show in Finder": the item's folder with the item selected
    function showItem(url) {
        url = String(url)
        const parent = url.replace(/\/+$/, "").replace(/\/[^\/]*$/, "") || "file:///"
        newWindow(parent, "", url)
    }
    function getInfo(url) {
        const w = infoComponent.createObject(null, { url: url, app: app })
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        return w
    }
    function getInfoOfAll(urls) {
        const w = multiInfoComponent.createObject(null, { urls: urls })
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        return w
    }
    function confirmDelete(urls, what) {
        const w = alertComponent.createObject(null, { message: "Are you sure you want to delete " + what + "?",
            info: (urls.length === 1 ? "This item" : "These items") + " will be deleted immediately. You can\u2019t undo this action.", okText: "Delete",
            action: () => FileOps.deleteNow(urls) })
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        w.requestActivate()
    }
    function alert(message) {
        const w = alertComponent.createObject(null, { message: message, info: "", okText: "OK", cancelText: "", action: null })
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        w.requestActivate()
    }
    property Connections failures: Connections {
        target: FileOps
        function onFailed(message) { app.alert(message) }
        function onQuitDelayed() { for (const w of app.windows.slice()) w.close() }
        // a KIO job asks (name conflict, unreadable item, worker question): a Golden Gate alert, never KDE's dialogs
        function onAskUser(prompt) {
            const w = jobAlertComponent.createObject(null, { prompt: prompt })
            w.closing.connect(() => w.destroy(1))
            Shadow.attach(w)
            w.show()
            w.requestActivate()
        }
    }
    property Component jobAlertComponent: Component { JobAlert {} }
    property var optionsWindow: null
    function viewOptions(win) {
        if (optionsWindow) { optionsWindow.close(); return }   // Cmd+J toggles, like Finder
        optionsWindow = optionsComponent.createObject(null, { finderWindow: win })
        optionsWindow.finderWindow = Qt.binding(() => app.activeWindow)
        optionsWindow.closing.connect(() => { const o = optionsWindow; optionsWindow = null; o.destroy(1) })
        Shadow.attach(optionsWindow)
        optionsWindow.show()
    }

    // ---- menu bar (Shelf's global menu, exported over com.canonical.dbusmenu by MenuExport)
    function quoted(b) {
        const urls = b ? b.selectedUrls() : []
        if (urls.length === 1) { const e = b.entryFor(urls[0]); return " \u201c" + (e ? e.name : "") + "\u201d" }
        return urls.length > 1 ? " " + urls.length + " Items" : ""
    }
    function buildMenu() {
        const w = activeWindow
        const b = w ? w.browser : null
        const has = !!b
        const sel = has ? b.selectionCount : 0
        const mod = has && b.canModify
        const apps = has ? b.openWithApps() : []
        const sortRole = has ? b.sortRole : "name", groupBy = has ? b.groupBy : ""
        const chosen = has && sel === 1 ? b.entryFor(b.selectedUrls()[0]) : null
        const local = has && mod && (b.selectedTargets()[0] || "").startsWith("file:")
        const targets = local ? b.selectedTargets() : []
        const view = has ? b.view : "icons"
        const tabs = w ? w.tabs.length : 0
        const sep = { separator: true }
        const it = (text, command, shortcut, enabled) => ({ text: text, command: command, shortcut: shortcut || "", enabled: enabled !== false && (has || command === "newWindow" || command === "help") })
        const place = (text, symbol, command, shortcut, enabled) => Object.assign(it(text, command, shortcut, enabled), { symbol: symbol })
        const radio = (text, command, shortcut, on) => Object.assign(it(text, command, shortcut), { radio: true, checked: on })
        const check = (text, command, on) => Object.assign(it(text, command), { checked: on })
        const winItems = windows.map((x, i) => ({ text: x.title, command: "window:" + i, checked: x === w }))
        return [
            { text: "File", children: [
                it("New Finder Window", "newWindow", "\u2318N"),
                it("New Folder", "newFolder", "\u21E7\u2318N", has && b.writable),
                it("New Smart Folder", "smartFolder", "\u2325\u2318N"),
                it("New Tab", "newTab", "\u2318T"),
                it("New Folder with Selection" + (sel > 1 ? " (" + sel + " Items)" : ""), "folderWith", "\u2303\u2318N", mod && b.writable),
                it("Open", "open", "\u2318O", sel > 0),
                it("Open in New Tab", "openInTab", "\u2303\u2318O", !!chosen && chosen.isDir),
                { text: "Open With", enabled: apps.length > 0,
                  children: apps.map(a => ({ text: a.name + (a.isDefault ? " (default)" : ""), command: "openWith:" + a.id })) },
                it(tabs > 1 ? "Close Tab" : "Close Window", "closeTab", "\u2318W"),
                sep,
                it("Get Info", "getInfo", "\u2318I"),
                it("Get Summary Info", "summaryInfo", "\u2303\u2318I", sel > 1),
                it(sel > 1 ? "Rename " + sel + " Items\u2026" : "Rename", "rename", "", sel > 0 && b.writable),
                sep,
                it("Compress" + quoted(b), "compress", "", mod && b.writable),
                it("Duplicate", "duplicate", "\u2318D", mod),
                it("Make Alias", "alias", "\u2303\u2318A", mod && b.writable),
                it("Show Original", "original", "\u2318R", has && b.aliasSelected),
                it("Quick Look" + quoted(b), "quickLook", "\u2318Y", sel > 0),
                sep,
                has && b.inTrash ? it("Put Back", "putBack", "", sel > 0) : it("Move to Trash", "trash", "\u2318\u232B", mod),
                it("Delete Immediately\u2026", "deleteNow", "\u2325\u2318\u232B", mod || (has && b.inTrash && sel > 0)),
                it("Eject", "eject", "\u2318E", has && w.ejectable() !== ""),
                sep,
                { text: "Tags", enabled: local, children: ["Red", "Orange", "Yellow", "Green", "Blue", "Purple", "Gray"].map(t =>
                    check(t, "tag:" + t, targets.length > 0 && targets.every(u => FileOps.tags(u).indexOf(t) >= 0))) },
                sep,
                it("Find", "find", "\u2318F") ] },
            { text: "Edit", children: [
                it(FileOps.undoText || "Undo", "undo", "\u2318Z", FileOps.undoText !== ""),
                it(FileOps.redoText || "Redo", "redo", "\u21E7\u2318Z", FileOps.redoText !== ""),
                sep,
                it("Copy" + quoted(b), "copy", "\u2318C", sel > 0),
                it("Paste Item", "paste", "\u2318V", has && b.writable && FileOps.canPaste),
                it("Move Item Here", "moveHere", "\u2325\u2318V", has && b.writable && FileOps.canPaste),
                it("Select All", "selectAll", "\u2318A"),
                it("Deselect All", "selectNone", "\u2325\u2318A", sel > 0),
                sep,
                it("Copy as Pathname", "copyPaths", "\u2325\u2318C", sel > 0) ] },
            { text: "View", children: [
                radio("as Icons", "view:icons", "\u23181", view === "icons"),
                radio("as List", "view:list", "\u23182", view === "list"),
                radio("as Columns", "view:columns", "\u23183", view === "columns"),
                radio("as Gallery", "view:gallery", "\u23184", view === "gallery"),
                sep,
                Object.assign(it("Use Groups", "useGroups", "\u2303\u23180"), { checked: groupBy !== "" }),
                { text: "Group By", enabled: has, children: [["", "None"]].concat(sortKeys).map(k => radio(k[1], "group:" + k[0], "", groupBy === k[0])) },
                { text: "Sort By", enabled: has, children: sortKeys.map(k => radio(k[1], "sort:" + k[0], "", has && sortRole === k[0] && !b.placed)) },
                it(sel > 0 ? "Clean Up Selection" : "Clean Up", "cleanUp", "", has && b.placed),
                { text: "Clean Up By", enabled: has && view === "icons" && b.writable && groupBy === "", children: sortKeys.map(k => it(k[1], "cleanUpBy:" + k[0])) },
                sep,
                it(FinderConfig.showSidebar ? "Hide Sidebar" : "Show Sidebar", "sidebar", "\u2303\u2318S"),
                it(FinderConfig.showPathBar ? "Hide Path Bar" : "Show Path Bar", "pathBar", "\u2325\u2318P"),
                it(FinderConfig.showStatusBar ? "Hide Status Bar" : "Show Status Bar", "statusBar", "\u2318/"),
                it(FinderConfig.showPreview ? "Hide Preview" : "Show Preview", "preview", "\u21E7\u2318P"),
                it(FinderConfig.showHidden ? "Hide Hidden Files" : "Show Hidden Files", "hidden", "\u21E7\u2318."),
                sep,
                it(optionsWindow ? "Hide View Options" : "Show View Options", "viewOptions", "\u2318J") ] },
            { text: "Go", children: [
                it("Back", "back", "\u2318[", has && b.canGoBack),
                it("Forward", "forward", "\u2318]", has && b.canGoForward),
                it("Enclosing Folder", "up", "\u2318\u2191", has && FileOps.parentUrl(b.location) !== ""),
                sep,
                place("Recents", "clock", "go:recentlyused:/files", "\u21E7\u2318F"),
                place("Documents", "doc", "go:file://" + Places.folder("documents"), "\u21E7\u2318O"),
                place("Desktop", "menubar.dock.rectangle", "go:file://" + Places.folder("desktop"), "\u21E7\u2318D"),
                place("Downloads", "arrow.down.circle", "go:file://" + Places.folder("downloads"), "\u2325\u2318L"),
                place("Home", "house", "go:" + homeUrl, "\u21E7\u2318H"),
                place("Computer", "laptopcomputer", "go:file:///", "\u21E7\u2318C"),
                place("Network", "network", "go:" + Places.networkUrl, "\u21E7\u2318K", Places.networkUrl !== ""),
                place("Applications", "appstore", "go:applications:/", "\u21E7\u2318A"),
                place("Trash", "trash", "go:trash:/"),
                sep,
                { text: "Recent Folders", enabled: has && FinderConfig.recentFolders.length > 0, children: FinderConfig.recentFolders
                    .map(u => it(FileOps.displayName(u), "go:" + u)).concat([sep, it("Clear Menu", "clearRecents")]) },
                sep,
                it("Go to Folder\u2026", "goTo", "\u21E7\u2318G"),
                it("Connect to Server\u2026", "connect", "\u2318K") ] },
            { text: "Window", children: [
                it("Minimize", "minimize", "\u2318M"),
                it("Zoom", "zoom"),
                sep,
                it("Show Previous Tab", "prevTab", "\u2303\u21E7\u21E5", tabs > 1),
                it("Show Next Tab", "nextTab", "\u2303\u21E5", tabs > 1),
                it("Move Tab to New Window", "tearOff", "", tabs > 1),
                it("Merge All Windows", "mergeAll", "", windows.length > 1),
                sep ].concat(winItems) },
            { text: "Help", children: [ it("Finder Help", "help", "\u2318?") ] }
        ]
    }
    function runMenu(cmd) {
        if (cmd === "newWindow" && !activeWindow) { newWindow("", "", ""); return }
        if (cmd === "help") { help(); return }
        if (cmd.startsWith("window:")) {
            const x = windows[parseInt(cmd.slice(7))]
            if (x) { x.show(); x.raise(); x.requestActivate() }
            return
        }
        if (activeWindow) activeWindow.run(cmd)
    }
    property Connections menuBar: Connections {
        target: MenuExport
        function onAboutToShowRequested() { MenuExport.menu = app.buildMenu() }
        function onTriggered(command) { app.runMenu(command) }
    }

    function confirmEmptyTrash() {
        if (!FileOps.trashFull)
            return
        const w = alertComponent.createObject(null, {})
        w.closing.connect(() => w.destroy(1))
        Shadow.attach(w)
        w.show()
        w.requestActivate()
    }

    Component.onCompleted: {
        MenuExport.menu = buildMenu()
        if (initialHelp)
            help()
        else if (initialInfo.length)
            for (const u of initialInfo) getInfo(u)
        else if (initialSelect)
            showItem(initialLocation)
        else
            newWindow(initialLocation, initialView, "")
        FileOps.recoverInterrupted()
    }
}
