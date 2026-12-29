import QtQuick
import ShelfKit
import ShelfFinder

// One Finder tab: location + history, the per-folder view (FinderConfig), selection, rename state and the
// commands the toolbar, menus and shortcuts call. Hosts the current view, the path bar and the status bar.
Item {
    id: browser
    required property var window
    required property var app
    property string startUrl
    property string startView
    property string startSelect
    anchors.fill: parent
    visible: window.browser === browser

    property string location: ""
    property string view: "icons"
    property var history: []          // [{url, view}]
    property int historyIndex: -1
    property string search: ""
    property bool searchEverywhere: true   // the scope bar: This Mac (Finder's default) or the current folder
    readonly property bool canSearchHere: scheme === "file"
    property var selection: ({})      // url -> true
    property string anchorUrl: ""     // shift-range anchor (last plain/Cmd click)
    property string cursorUrl: ""     // keyboard focus: moves with arrows; shift+arrow extends anchor..cursor
    property string renaming: ""      // url being renamed in place
    property string pendingSelect: "" // select once the model shows it (new folder, rename, paste, show in Finder)
    property bool pendingRename: false
    property string columnRoot: ""    // column view: the left-most column's folder
    property var activeModel: folder  // the column view points this at the focused column's model
    property var currentView: viewLoader.item
    // how this folder is shown (View Options), kept per folder in FinderConfig
    property string sortRole: "name"
    property bool sortAscending: true
    property string groupBy: ""
    property real iconSize: Tokens.finderIconSize
    property bool folderSizes: false
    readonly property real iconCellWidth: Math.max(Tokens.finderIconCellWidth, iconSize + Tokens.finderIconCellWidth - Tokens.finderIconSize)
    function loadOptions(url) {
        places = panel ? {} : FinderConfig.places(url)
        const o = FinderConfig.options(url)
        sortRole = o.sortRole; sortAscending = o.sortAscending; groupBy = panel ? "" : o.groupBy
        iconSize = panel ? Tokens.finderIconSize : o.iconSize; folderSizes = !panel && o.folderSizes
    }
    function setOption(key, value) {
        browser[key] = value
        if (!panel) FinderConfig.setOption(location, key, value)
    }
    // Icons moved by hand (icon view, no groups): where each one is, by the last part of its URL. Sorting or Clean Up By puts them
    // back in order.
    property var places: ({})
    readonly property bool placed: view === "icons" && groupBy === "" && writable && Object.keys(places).length > 0
    readonly property int freeIconsMax: 1000   // all of them are built at once: larger folders stay in order
    function placeKey(url) { return url.replace(/\/+$/, "").replace(/^.*\//, "") }
    function placeOf(url) { const k = placeKey(url); return Object.prototype.hasOwnProperty.call(places, k) ? places[k] : null }   // a file can be called "constructor"
    function setPlaces(p) { places = p; FinderConfig.setPlaces(location, p) }
    // the dragged icons let go at (x, y) of the view's content; at(row): where the icons are now. false: not ours
    function moveIcons(drop, x, y, at) {
        if (!dragging || !writable || searching || panel || dragUrl === "" || FileOps.dropCopies(drop.proposedAction, drop.formats) || folder.count > freeIconsMax) return false
        const p = {}, from = folder.indexOfUrl(dragUrl)
        if (from < 0) return false   // it comes from another folder
        for (let i = 0; i < folder.count; ++i) { const q = at(i); p[placeKey(folder.urlAt(i))] = [Math.round(q.x), Math.round(q.y)] }
        const was = p[placeKey(dragUrl)]   // the drag image hangs from the pointer by its corner
        const dx = x - (iconCellWidth - iconSize) / 2 - was[0], dy = y - (Tokens.finderIconTileHeight - Tokens.finderIconSize) / 2 - was[1]
        for (const u of isSelected(dragUrl) ? selectedUrls() : [dragUrl]) {
            const k = placeKey(u)
            if (p[k]) p[k] = [Math.max(0, Math.round(p[k][0] + dx)), Math.max(0, Math.round(p[k][1] + dy))]
        }
        springHome = null
        setPlaces(p)
        drop.accept(Qt.CopyAction)
        return true
    }
    function cleanUp() { if (placed && currentView && currentView.cleanUp) currentView.cleanUp() }
    function cleanUpBy(role) {
        setPlaces({})
        setSort(role)
    }
    function setSort(role) {   // names from A, dates and sizes from the newest and largest
        setPlaces({})
        if (role === sortRole) return
        setOption("sortAscending", role === "name" || role === "kind" || role === "tags")
        setOption("sortRole", role)
    }

    // ---- Open/Save panel mode (portal/qml/FilePanel.qml hosts this same browser): files open nothing, Return and
    // double-click hand the item to the panel, no rename/context menu, and the panel's view choice stays out of
    // Finder's per-folder view memory. panelAllows(name, mime, isDir) says whether the panel's filters accept an
    // item (others are drawn dimmed and can't be chosen).
    property bool panel: false
    property bool panelMultiple: false
    property var panelAllows: null
    signal panelChose(var entry)     // double-click / Return on an item the panel accepts
    signal panelDefault()            // Return with nothing to open: the panel's default button
    // the dimmed file clicked last: it can't be chosen, but Quick Look shows it
    property string peekUrl: ""
    function itemOpacity(url, name, mime, isDir) {
        return !panel || isDir || allows(name, mime, false) ? 1 : url === peekUrl ? (1 + Tokens.filePanelDimmedOpacity) / 2 : Tokens.filePanelDimmedOpacity
    }
    Component.onDestruction: if (panel && quickLookUrl !== "") FileOps.hideQuickLook()
    function allows(name, mime, isDir) { return !panel || !panelAllows || panelAllows(name, mime, isDir) }

    readonly property bool searching: search !== ""
    readonly property string effectiveView: (searching || scheme === "smart") && view === "columns" ? "list" : view
    readonly property int selectionCount: Object.keys(selection).length
    readonly property string scheme: location.split(":")[0]
    readonly property bool writable: scheme === "file" && !searching
    readonly property bool canGoBack: historyIndex > 0
    readonly property bool canGoForward: historyIndex < history.length - 1
    readonly property string title: searching ? "Searching \u201c" + (searchEverywhere || !canSearchHere ? "This Mac" : FileOps.displayName(location)) + "\u201d"
                                              : FileOps.displayName(location)

    FolderModel {
        id: folder
        url: browser.effectiveView === "columns" ? "" : browser.location
        showHidden: FinderConfig.showHidden
        search: browser.search
        searchEverywhere: browser.searchEverywhere
        sortRole: browser.sortRole; sortAscending: browser.sortAscending; groupBy: browser.groupBy
        folderSizes: browser.folderSizes && browser.effectiveView === "list"
        onCompleted: browser.applyPending()
        onCountChanged: browser.applyPending()
    }

    Component.onCompleted: {
        go(startUrl, startView)
        if (startSelect) {
            pendingSelect = startSelect
            applyPending()
        }
    }

    // ---- navigation
    function normalise(u) {
        u = String(u)
        if (u.endsWith(":")) u += "/"
        if (u.length > 8 && u.endsWith("/") && !u.endsWith(":/") && !u.endsWith(":///")) u = u.replace(/\/+$/, "")
        return u
    }
    function go(url, forcedView, fromColumns) {
        url = normalise(url)
        if (url === "" || url === location && !forcedView)
            return
        const v = forcedView || (fromColumns || panel ? view : FinderConfig.viewFor(url))
        const h = history.slice(0, historyIndex + 1)
        h.push({ url: url, view: v })
        history = h
        historyIndex = h.length - 1
        enter(url, v, fromColumns)
    }
    function enter(url, v, fromColumns) {
        search = ""
        selection = ({})
        anchorUrl = ""
        cursorUrl = ""
        renaming = ""
        if (v === "columns" && (!fromColumns || columnRoot === "" || !url.startsWith(columnRoot)))
            columnRoot = url
        loadOptions(url)
        location = url
        view = v
        if (!panel) Qt.callLater(FinderConfig.addRecentFolder, url)
        focusView()
    }
    function back() {
        if (!canGoBack) return
        const from = location
        historyIndex -= 1
        const e = history[historyIndex]
        enter(e.url, e.view, e.view === "columns")
        if (from.startsWith(e.url + "/")) {   // coming back up: select the folder we came from
            pendingSelect = e.url + "/" + from.slice(e.url.length + 1).split("/")[0]
            applyPending()
        }
    }
    function forward() {
        if (!canGoForward) return
        historyIndex += 1
        const e = history[historyIndex]
        enter(e.url, e.view, e.view === "columns")
    }
    function up() {
        const p = FileOps.parentUrl(location)
        if (p === "") return
        const from = location
        go(p, "", view === "columns")
        pendingSelect = from
        applyPending()
    }
    function setView(v) {
        if (v === view) return
        if (v === "columns") columnRoot = location
        view = v
        if (!panel) FinderConfig.setView(location, v)
        if (historyIndex >= 0) {
            const h = history.slice()
            h[historyIndex] = { url: location, view: v }
            history = h
        }
        focusView()
    }
    function focusView() {
        if (!currentView) return
        currentView.focus = true
        currentView.forceActiveFocus()
    }

    // ---- items
    function entryFor(url) {
        const r = activeModel ? activeModel.indexOfUrl(url) : -1   // columns have none for a moment while they change
        return r >= 0 ? activeModel.get(r) : null
    }
    function openEntry(e) {
        if (!e) return
        if (panel && !e.isDir) {   // folders still open (navigate) in a panel, even when folders are what it picks
            if (allows(e.name, e.mime, false)) panelChose(e)
            return
        }
        if (e.isDir) {
            const target = scheme === "trash" || !e.targetUrl ? e.url : e.targetUrl
            go(target, "", view === "columns")
        } else if (scheme !== "trash") {
            const target = e.appId ? e.url : (e.targetUrl || e.url)
            if (FileOps.isArchive(e.mime) && target.startsWith("file:"))
                pendingSelect = FileOps.extract(target)   // Archive Utility: expand beside the archive
            else
                FileOps.open(target)
        }
    }
    function openSelection() {
        const urls = selectedUrls()
        if (urls.length === 1) {
            openEntry(entryFor(urls[0]))
        } else {
            for (const u of urls) {
                const e = entryFor(u)
                if (e && !e.isDir) openEntry(e)
            }
        }
    }
    function selectedUrls() { return Object.keys(selection) }
    function selectedInOrder() {   // as they stand in the view
        return selectedUrls().map(u => [activeModel.indexOfUrl(u), u]).filter(p => p[0] >= 0).sort((a, b) => a[0] - b[0]).map(p => p[1])
    }
    function isSelected(url) { return selection[url] === true }
    function select(url, modifiers) {
        modifiers = panel && !panelMultiple ? 0 : (modifiers || 0)
        if (panel && panelAllows) {   // dimmed files (filtered out, or any file in a Save panel) can't be selected
            const row = activeModel.indexOfUrl(url)
            if (row >= 0 && !activeModel.isDirAt(row)) {
                const e = activeModel.get(row)
                if (!allows(e.name, e.mime, false)) {   // ... only looked at (Space)
                    if (modifiers) return
                    selection = {}
                    anchorUrl = peekUrl = url
                    cursorUrl = ""
                    return
                }
            }
        }
        if (modifiers & (Qt.MetaModifier | Qt.ControlModifier)) {
            const s = Object.assign({}, selection)
            if (s[url]) delete s[url]; else s[url] = true
            selection = s
            anchorUrl = url
            cursorUrl = url
        } else if ((modifiers & Qt.ShiftModifier) && anchorUrl !== "") {
            const a = activeModel.indexOfUrl(anchorUrl), b = activeModel.indexOfUrl(url)
            if (a < 0 || b < 0) { selectOnly(url); return }
            const s = {}
            for (const u of activeModel.urlsInRange(a, b)) s[u] = true
            selection = s
            cursorUrl = url   // the anchor stays put, so repeated shift+arrows keep growing/shrinking the range
        } else {
            selectOnly(url)
        }
    }
    function selectOnly(url) {
        const s = {}
        if (url) s[url] = true
        selection = s
        peekUrl = ""
        anchorUrl = url || ""
        cursorUrl = url || ""
    }
    // keyboard cursor row (-1: nothing selected yet)
    function cursorRow() {
        const u = cursorUrl !== "" && selection[cursorUrl] ? cursorUrl : anchorUrl
        return u === "" ? -1 : activeModel.indexOfUrl(u)
    }
    function selectRow(row, modifiers) {
        if (row < 0 || row >= activeModel.count) return
        select(activeModel.urlAt(row), modifiers)
        if (currentView && currentView.revealRow) currentView.revealRow(row)
    }
    function selectAll() {
        if (panel && !panelMultiple) return
        const s = {}
        for (const u of activeModel.urlsInRange(0, activeModel.count - 1)) s[u] = true
        selection = s
    }
    // items that went away (trashed, renamed, undone elsewhere) leave the selection, so the preview, menus and
    // keyboard cursor don't act on files that no longer exist
    function pruneSelection() {
        const urls = Object.keys(selection)
        if (urls.length === 0 || !activeModel || activeModel.loading) return
        const keep = urls.filter(u => activeModel.indexOfUrl(u) >= 0)
        if (keep.length === urls.length) return
        const s = {}
        for (const u of keep) s[u] = true
        selection = s
        if (keep.indexOf(cursorUrl) < 0) cursorUrl = keep.length ? keep[0] : ""
        if (keep.indexOf(anchorUrl) < 0) anchorUrl = cursorUrl
    }
    Connections {
        target: browser.activeModel
        ignoreUnknownSignals: true
        function onCountChanged() { Qt.callLater(browser.pruneSelection) }
        // deleted, undone or moved away while it was open: an empty window with its name let one go on working nowhere
        function onFolderGone() {
            let p = browser.location
            while (p !== "" && !FileOps.exists(p)) p = FileOps.parentUrl(p)
            if (p !== "" && p !== browser.location) browser.go(p, "", browser.view === "columns")
        }
    }
    function applyPending() {
        if (pendingSelect === "") return
        const row = activeModel.indexOfUrl(pendingSelect)
        if (row < 0) return
        selectOnly(pendingSelect)
        if (pendingRename) renaming = pendingSelect
        pendingSelect = ""
        pendingRename = false
        if (currentView && currentView.revealRow) currentView.revealRow(row)
    }

    // ---- commands
    function startRename() {
        if (panel) {   // Return in a panel: open the selected folder / choose the selected file, else the default button
            const sel = selectedUrls()
            const e = sel.length === 1 ? entryFor(sel[0]) : null
            if (e && e.isDir && !allows(e.name, e.mime, true)) openEntry(e)
            else panelDefault()
            return
        }
        const urls = selectedUrls()
        if (urls.length === 1 && writable) renaming = urls[0]
        else if (urls.length > 1 && writable) window.renameItems(browser)
    }
    function commitRename(url, text) {
        renaming = ""
        const dest = FileOps.rename(url, text)
        if (dest !== "") {
            pendingSelect = dest
            const p = Object.assign({}, places), k = placeKey(url)
            if (placeOf(url)) { p[placeKey(dest)] = p[k]; delete p[k]; setPlaces(p) }
        }
        Qt.callLater(focusView)   // once the field is gone
    }
    function cancelRename() {
        renaming = ""
        Qt.callLater(focusView)
    }
    function newFolder() {
        if (!writable) return
        pendingSelect = FileOps.newFolder(location, activeModel.names())
        pendingRename = true
        applyPending()
    }
    // the real files behind the selection (search results, Recents and tag lists point at local files)
    function selectedTargets() {
        return selectedUrls().map(u => { const e = entryFor(u); return e && e.targetUrl ? e.targetUrl : u })
    }
    readonly property bool inTrash: scheme === "trash"
    readonly property bool canModify: selectionCount > 0 && !inTrash && scheme !== "applications"
    function duplicate() {
        if (!canModify) return
        const made = FileOps.duplicate(selectedTargets(), activeModel.names())
        if (made.length) { pendingSelect = made[0]; applyPending() }
    }
    function compress() {
        if (!canModify || !writable) return
        pendingSelect = FileOps.compress(selectedTargets(), location)
    }
    function newFolderWith() {
        if (!canModify || !writable) return
        pendingSelect = FileOps.newFolderWith(selectedTargets(), location)
        pendingRename = pendingSelect !== ""
        applyPending()
    }
    function makeAlias() {
        if (!canModify || !writable) return
        const made = FileOps.makeAlias(selectedTargets())
        if (made.length) { pendingSelect = made[0]; applyPending() }
    }
    readonly property bool aliasSelected: { const u = selectedUrls(); const e = u.length === 1 ? entryFor(u[0]) : null; return !!e && e.isLink }
    function showOriginal() {
        const to = aliasSelected ? FileOps.original(selectedUrls()[0]) : ""
        if (to !== "") app.showItem(to)
        else if (aliasSelected) app.alert("The original item can\u2019t be found.")
    }
    function openInTab() {
        for (const u of selectedUrls()) { const e = entryFor(u); if (e && e.isDir) window.newTab(e.targetUrl || e.url, "", "") }
    }
    function deleteNow() {
        if (canModify || (inTrash && selectionCount > 0)) app.confirmDelete(inTrash ? selectedUrls() : selectedTargets(), app.quoted(browser).trim())
    }
    function invertTag(tag) {   // on for all of them, unless all have it already
        const urls = selectedTargets().filter(u => u.startsWith("file:"))
        FileOps.setTag(urls, tag, !urls.every(u => FileOps.tags(u).indexOf(tag) >= 0))
    }
    function putBack() {
        if (inTrash && selectionCount > 0) FileOps.putBack(selectedUrls())
    }
    function copyPaths() {
        if (selectionCount > 0) FileOps.copyPaths(selectedTargets())
    }
    // Open With: apps for the first selected item's type
    function openWithApps() {
        const urls = selectedUrls()
        if (urls.length === 0 || inTrash) return []
        const e = entryFor(urls[0])
        return e && !e.isDir && !e.appId ? FileOps.openWithApps(e.mime) : []
    }
    function openWith(appId) {
        const files = selectedUrls().map(u => entryFor(u)).filter(e => e && !e.isDir).map(e => e.targetUrl || e.url)
        if (files.length) FileOps.openWith(files, appId)
    }
    function trashSelection() {
        const urls = selectedUrls()
        if (urls.length === 0 || scheme === "trash" || scheme === "applications") return
        FileOps.trash(selectedTargets())
        selection = ({})
    }
    function copySelection() {
        const urls = selectedUrls()
        if (urls.length) FileOps.copy(activeModel.dragUris(urls).split("\r\n"))
    }
    function paste(move) {
        if (writable) FileOps.paste(location, activeModel.names(), move)
    }
    function getInfo() {
        const urls = selectedUrls()
        if (urls.length > 10) { summaryInfo(); return }   // Finder: one window for all of them
        if (urls.length === 0 && scheme !== "smart") app.getInfo(location)
        for (const u of urls) {
            const e = entryFor(u)
            app.getInfo(e && e.targetUrl ? e.targetUrl : u)
        }
    }
    function summaryInfo() {
        const urls = selectedTargets()
        if (urls.length > 1) app.getInfoOfAll(urls); else getInfo()
    }
    // the drag image: the item's own icon (folder / app / document sheet with its extension), like Finder
    function dragImage(name, isDir, appIcon, path, mime) {
        if (AssetPaths.iconRevision < 0) return ""   // read here: another icon set or style draws it again
        if (appIcon) return AssetPaths.icon(appIcon, Tokens.darkIcons)
        if (isDir) return AssetPaths.icon(AssetPaths.folderIcon(path || "", ""), Tokens.darkIcons, true)
        return AssetPaths.docIcon(name, mime || "")
    }
    function dragUris(url) {
        return activeModel.dragUris(isSelected(url) ? selectedUrls() : [url])
    }
    // Space: Quick Look the selection (org.shelf.QuickLook1, toggles the panel like Finder)
    function quickLook() {
        let urls = selectedUrls()
        if (urls.length === 0 && peekUrl !== "" && activeModel.indexOfUrl(peekUrl) >= 0) urls = [peekUrl]
        if (urls.length === 0) return
        // One file: the arrows go on to its neighbours, and the selection goes along, as on macOS. (In a very big folder the
        // nearest ones: every one of them is a string over D-Bus.)
        let mapped = null
        quickLookWalks = urls.length === 1
        if (quickLookWalks) {
            const row = activeModel.indexOfUrl(urls[0]), from = Math.max(0, row - 500), to = Math.min(activeModel.count - 1, row + 500)
            if (row >= 0) { cursorUrl = urls[0]; urls = activeModel.urlsInRange(from, to); mapped = activeModel.localUrlsInRange(from, to) }
        }
        if (!mapped) mapped = activeModel.dragUris(urls).split("\r\n")
        const cur = Math.max(0, cursorUrl !== "" ? urls.indexOf(cursorUrl) : 0)
        const m = {}
        for (let i = 0; i < mapped.length && i < urls.length; ++i) m[mapped[i]] = urls[i]
        quickLooked = m
        quickLookUrl = urls[cur]
        sendZoomSource()
        FileOps.quickLook(mapped, cur)
    }
    // The panel zooms out of the previewed item's icon and back into it: keep the compositor told where that is
    // while the panel is up (its arrow keys, scrolling here; it follows window moves itself).
    property var quickLooked: ({})        // uri handed to Quick Look -> item url
    property bool quickLookWalks: false
    property string quickLookUrl: ""      // the item it shows ("" = not up, or not opened from this tab)
    function sendZoomSource() {
        if (quickLookUrl !== "") FileOps.quickLookFrom(iconRect(quickLookUrl))
    }
    function iconRect(url) {
        const it = currentView && currentView.iconItem ? currentView.iconItem(url) : null
        if (!it) return Qt.rect(0, 0, 0, 0)
        const r = it.mapToItem(null, 0, 0, it.width, it.height)
        const v = viewLoader.mapToItem(null, 0, 0, viewLoader.width, viewLoader.height)
        const cx = r.x + r.width / 2, cy = r.y + r.height / 2
        return cx > v.x && cx < v.x + v.width && cy > v.y && cy < v.y + v.height ? r : Qt.rect(0, 0, 0, 0)
    }
    Connections {
        target: FileOps
        enabled: browser.quickLookUrl !== ""
        function onQuickLookMoved(uri) { const u = browser.quickLooked[uri]; if (!u) return
            browser.quickLookUrl = u
            if (browser.quickLookWalks && browser.activeModel && browser.activeModel.indexOfUrl(u) >= 0) {
                browser.selectOnly(u)
                if (browser.currentView && browser.currentView.revealRow) browser.currentView.revealRow(browser.activeModel.indexOfUrl(u))
            }
            browser.sendZoomSource()
        }
        function onQuickLookVisible(visible) { if (!visible) browser.quickLookUrl = "" }
    }
    Connections {
        target: browser.quickLookUrl !== "" && browser.currentView ? browser.currentView.scroller : null
        ignoreUnknownSignals: true
        function onContentYChanged() { Qt.callLater(browser.sendZoomSource) }
    }
    // ---- dragging: the drag belongs to the tab, not to the row it began on (that row is gone once a folder opens)
    property string dragUrl: ""   // the icon the drag began on (icon view)
    function startDrag(uris, image, url) {
        if (uris === "") return
        dragUrl = url || ""
        dragSource.uris = uris
        dragSource.Drag.imageSource = image
        Qt.callLater(dragSource.begin)   // the drag runs a nested event loop: not inside the row's own handler
    }
    // rows take no presses meanwhile: the compositor keeps the button's release, and a row still waiting for it would
    // ignore the next click
    property bool dragging: false
    Item {
        id: dragSource
        property string uris
        Drag.dragType: Drag.Automatic
        Drag.imageSourceSize: Qt.size(Tokens.finderIconSize, Tokens.finderIconSize)
        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
        Drag.proposedAction: Qt.MoveAction
        Drag.onDragFinished: {
            Drag.active = false
            browser.dragging = false; FileOps.dragging = false
            browser.springBack()   // let go outside, or Esc (a drop has cleared springHome already)
        }
        function begin() {
            browser.dragging = true; FileOps.dragging = true
            Drag.mimeData = FileOps.dragData(uris.trim().split("\r\n"))
            Drag.active = true   // the drag starts with the next turn of the event loop
        }
    }

    // ---- spring-loaded folders: files held over a folder (or a sidebar item, or a tab) open it, so they can be dropped
    // deeper inside. Taking them out of the window again goes back to where it began.
    property var springArea: null      // the DropArea under the drag; null as soon as it is destroyed
    property string springUrl: ""
    property var springHome: null      // { url, view, history, index, root }
    function springOver(area, url) {
        if (area.containsDrag) {
            springArea = area
            springUrl = url
            springLeave.stop()
            if (url !== "" && url !== location && !panel) springTimer.restart(); else springTimer.stop()
        } else if (springArea === area) {
            springArea = null
            springTimer.stop()
            if (springHome) springLeave.restart()
        }
    }
    Timer {
        id: springTimer
        interval: Tokens.finderSpringDelayMs
        onTriggered: {
            if (!browser.springHome)
                browser.springHome = { url: browser.location, view: browser.view, history: browser.history, index: browser.historyIndex, root: browser.columnRoot }
            browser.go(browser.springUrl, "", browser.view === "columns")
        }
    }
    Timer { interval: Tokens.finderSpringLeaveMs / 2; repeat: true; running: browser.springHome !== null; onTriggered: FileOps.repeatDragMove() }
    Timer {   // out of every drop target; the next one normally follows at once
        id: springLeave
        interval: Tokens.finderSpringLeaveMs
        onTriggered: if (!browser.springArea) browser.springBack()
    }
    function springBack() {
        const h = springHome
        springHome = null
        springTimer.stop()
        springLeave.stop()
        if (!h || location === h.url) return
        history = h.history
        historyIndex = h.index
        enter(h.url, h.view, h.view === "columns")
        columnRoot = h.root
    }
    function dropOnto(drop, dest) {
        springHome = null   // dropped: the folder that opened stays
        springTimer.stop()
        springLeave.stop()
        if (!drop.hasUrls || dest === "") return
        // an open document by the icon in its title: the Trash refuses it
        if (dest.startsWith("trash:") && drop.formats.indexOf("application/x-shelf-document") >= 0) { drop.accepted = false; return }
        const urls = FileOps.dropUrls(drop.urls, drop.getDataAsString("application/x-shelf-files"))
        // Option copies; otherwise FileOps applies the macOS same-volume rule
        dropTarget = dest
        FileOps.drop(urls, dest, FileOps.dropCopies(drop.proposedAction, drop.formats) ? Qt.AltModifier : 0)
        drop.accept(Qt.CopyAction)
    }
    // a drop onto a folder reports the folder: don't select it (only items that arrived in this folder)
    property string dropTarget: ""
    function isDirTarget(url) { return url === dropTarget }
    Connections {
        target: FileOps
        function onTagsChanged() { if (browser.activeModel) browser.activeModel.refreshTags() }
        function onFinished(what, url) {
            const inHere = url.startsWith(browser.location + "/") && url.slice(browser.location.length + 1).indexOf("/") < 0
            if ((what === "copy" || what === "move" || what === "compress" || what === "extract" || what === "undo" || what === "putback") && inHere
                    && url !== browser.location && browser.visible && FileOps.exists(url) && !browser.isDirTarget(url)) {
                browser.pendingSelect = url
                browser.applyPending()
            }
        }
    }

    // ---- view area
    readonly property bool pathBarShown: FinderConfig.showPathBar && !panel
    readonly property bool statusBarShown: FinderConfig.showStatusBar && !panel
    readonly property real barsHeight: (pathBarShown ? Tokens.finderPathBarHeight : 0)
                                       + (statusBarShown ? Tokens.finderStatusBarHeight : 0)
    // search scope bar (ref -Finder-Search.png): "Search: This Mac | “Folder”"; in the Trash, Finder's
    // "Trash ... Empty" header instead
    Rectangle {
        id: scopeBar
        visible: browser.searching || browser.inTrash
        width: parent.width
        height: visible ? Tokens.finderScopeBarHeight : 0
        color: Tokens.finderContent
        Text {
            visible: !browser.searching
            x: Tokens.finderScopePillPadX * 1.5; anchors.verticalCenter: parent.verticalCenter
            text: "Trash"; font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelSecondary
        }
        Rectangle {
            visible: !browser.searching
            anchors.right: parent.right; anchors.rightMargin: Tokens.finderScopePillPadX * 1.5
            anchors.verticalCenter: parent.verticalCenter
            width: emptyLabel.implicitWidth + 4 * Tokens.finderScopePillPadX
            height: emptyLabel.implicitHeight + 2 * Tokens.finderScopePillPadY
            radius: height / 2
            color: Tokens.settingsControl
            opacity: FileOps.trashFull ? 1 : 0.5
            Text { id: emptyLabel; anchors.centerIn: parent; text: "Empty"; font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary }
            TapHandler { enabled: FileOps.trashFull; onTapped: browser.app.confirmEmptyTrash() }
        }
        Row {
            visible: browser.searching
            x: Tokens.finderScopePillPadX * 1.5; anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.finderScopePillPadX / 2
            Text { anchors.verticalCenter: parent.verticalCenter; text: "Search:"; font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelSecondary }
            Repeater {
                model: browser.canSearchHere ? [[true, "This Mac"], [false, "\u201c" + FileOps.displayName(browser.location) + "\u201d"]] : [[true, "This Mac"]]
                Rectangle {
                    required property var modelData
                    readonly property bool on: modelData[0] === (browser.searchEverywhere || !browser.canSearchHere)
                    anchors.verticalCenter: parent.verticalCenter
                    width: scopeLabel.implicitWidth + 2 * Tokens.finderScopePillPadX
                    height: scopeLabel.implicitHeight + 2 * Tokens.finderScopePillPadY
                    radius: height / 2
                    color: on ? Tokens.finderViewPill : "transparent"
                    Text {
                        id: scopeLabel
                        anchors.centerIn: parent
                        text: parent.modelData[1]
                        font: Tokens.subheadlineStyleFont
                        color: Tokens.labelPrimary
                    }
                    TapHandler { onTapped: browser.searchEverywhere = parent.modelData[0] }
                }
            }
        }
        Rectangle {   // keeps the search as a smart folder in the sidebar
            objectName: "saveSearch"
            visible: browser.searching && !browser.panel
            anchors.right: parent.right; anchors.rightMargin: Tokens.finderScopePillPadX * 1.5
            anchors.verticalCenter: parent.verticalCenter
            width: saveLabel.implicitWidth + 4 * Tokens.finderScopePillPadX
            height: saveLabel.implicitHeight + 2 * Tokens.finderScopePillPadY
            radius: height / 2
            color: Tokens.settingsControl
            Text { id: saveLabel; anchors.centerIn: parent; text: "Save"; font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary }
            TapHandler { onTapped: browser.window.saveSearch() }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.separator }
    }
    readonly property bool previewShown: FinderConfig.showPreview && !panel && effectiveView !== "columns"   // columns have their own
    Loader {
        active: browser.previewShown
        x: viewLoader.width; y: scopeBar.height
        width: Tokens.finderPreviewWidth; height: viewLoader.height
        sourceComponent: Item {
            readonly property var chosen: { const u = Object.keys(browser.selection); return u.length === 1 && folder.count >= 0 ? browser.entryFor(u[0]) : null }
            Rectangle { width: 1; height: parent.height; color: Tokens.finderDivider }
            PreviewPane { anchors.fill: parent; visible: !!parent.chosen; entry: parent.chosen }
            Text {
                visible: !parent.chosen
                anchors.centerIn: parent
                text: browser.selectionCount > 1 ? browser.selectionCount + " items" : "No Selection"
                font: Tokens.title3StyleFont; color: Tokens.labelTertiary
            }
        }
    }
    Loader {
        id: viewLoader
        y: scopeBar.height
        width: parent.width - (browser.previewShown ? Tokens.finderPreviewWidth : 0)
        height: parent.height - browser.barsHeight - scopeBar.height
        sourceComponent: browser.effectiveView === "list" ? listComp
                       : browser.effectiveView === "columns" ? columnsComp
                       : browser.effectiveView === "gallery" ? galleryComp : browser.groupBy !== "" ? groupedComp : browser.placed ? freeComp : iconsComp
        onLoaded: {
            browser.activeModel = browser.effectiveView === "columns" ? item.activeModel : folder
            if (browser.visible) item.forceActiveFocus()
        }
    }
    Connections {
        target: viewLoader.item
        ignoreUnknownSignals: true
        function onActiveModelChanged() { browser.activeModel = viewLoader.item.activeModel }
    }
    // Children that take a `browser` property can't say `browser: browser`: the name resolves to their own
    // (still unset) property, not this item's id, so every view, the path/status bars and the context menu used to
    // get `undefined` and clicks, double-clicks, keys and menus silently did nothing.
    readonly property Item browserTab: browser
    readonly property var folderModel: folder
    Component { id: iconsComp; IconView { browser: browserTab; model: folder } }
    Component { id: freeComp; FreeIcons { browser: browserTab; folder: browserTab.folderModel } }
    Component { id: groupedComp; GroupedIcons { browser: browserTab; folder: browserTab.folderModel } }
    Component { id: listComp; ListModeView { browser: browserTab; model: folder } }
    Component { id: columnsComp; ColumnView { browser: browserTab } }
    Component { id: galleryComp; GalleryView { browser: browserTab; model: folder } }

    PathBar {
        visible: browser.pathBarShown
        browser: browserTab
        y: viewLoader.y + viewLoader.height
        width: parent.width
    }
    StatusBar {
        visible: browser.statusBarShown
        browser: browserTab
        y: parent.height - height
        width: parent.width
    }
    Loader {   // panels have no Finder context menu
        id: menu
        active: !browser.panel
        sourceComponent: Component { ActionMenu { browser: browserTab } }
    }
    property string smartUrl: ""   // the smart folder in the sidebar the menu is for
    function deleteSmartFolder() {
        FinderConfig.removeSmartFolder(smartUrl)
        if (location === smartUrl) go(app.homeUrl)
    }
    function showMenu(x, y, item) { if (menu.item) menu.item.popupAt(x, y, item) }
}
