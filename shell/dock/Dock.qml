import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "../menubar/Menus.js" as Menus

// Dock (IDEA.md 5.2). Golden Gate: a very clear glass shelf (ref 03; Low End Mac: "way more transparent vs
// Tahoe"): pinned apps | recent apps | separator | minimized windows, Downloads stack, Trash; running dots, name
// bubble on hover, launch bounce. Settings > Desktop & Dock picks the edge (bottom, left, right), auto-hide, whether
// minimized windows get their own tiles, and the recent-apps section.
// The surface is deeper than the shelf (bubble + bounce room, magnification, drag-out); glass covers only the shelf
// via setBlurRect and input is clipped to it. The shelf sits Tokens.dockBottomMargin from the screen edge inside the
// surface (the surface itself touches the edge, so an auto-hidden Dock can watch the edge pixels).
Window {
    id: dock
    property bool covered: false   // a full-screen app is in front (Main.qml): draw nothing
    onCoveredChanged: { dock.contentItem.opacity = covered ? 0 : 1; applyRegions() }
    // System Settings > Desktop & Dock > Position on screen
    readonly property string edge: ShellSettings.dockPosition
    readonly property bool vertical: edge !== "bottom"
    // System Settings > Desktop & Dock > Size / Magnification (0 = token default)
    readonly property real chosenSize: ShellSettings.dockSize > 0
        ? Math.max(Tokens.dockIconMin, Math.min(Tokens.dockIconMax, ShellSettings.dockSize)) : Tokens.dockIconSize
    readonly property real chosenMagnified: ShellSettings.dockMagnifiedSize > 0
        ? Math.min(Tokens.dockIconMax, ShellSettings.dockMagnifiedSize) : Tokens.dockMagnifiedMax
    // A Dock longer than its edge shrinks its icons until it fits (macOS), most visibly on a side Dock: the tile and
    // separator counts and the surface length only, never the icon size itself (no binding loop). With
    // magnification on it leaves room for the magnified icons too: the cosine bump adds (magnified - icon) x
    // neighbours x 4 / pi to the length, so the ends never run off the screen while the pointer sweeps.
    readonly property real fitSize: {
        // separators scale with the icon (sepPitch = icon x dockSeparatorPitch), so they count as that much of a tile
        const room = along - 2 * (Tokens.dockPadding + Tokens.dockFitMargin) + Tokens.dockSpacing - tileCount * Tokens.dockSpacing
        const k = sepCount * Tokens.dockSeparatorPitch
        const plain = Math.floor(room / (tileCount + k))
        const n = Tokens.dockMagnificationNeighbours * 4 / Math.PI, m = chosenMagnified
        if (!magnify || plain >= m || tileCount <= n) return plain
        return Math.min(plain, Math.floor((room - m * n) / (tileCount - n + k)))
    }
    readonly property real iconSize: along > 0 ? Math.max(Tokens.dockFitMin, Math.min(chosenSize, fitSize)) : chosenSize
    readonly property real magnifiedMax: Math.max(iconSize, chosenMagnified)
    // Depth of the surface away from its edge: name bubble (26 + 12 gap) + launch bounce, the magnified icons, and the
    // drag-out area. Sized for the largest Dock (icon max, fully magnified, dragging) and never changed while the
    // Dock is on one edge: a layer surface resize is a configure round trip, and resizing it on every Size-slider
    // step, drag start or magnification toggle made the Dock flash. Input is clipped to the shelf, so the extra area
    // costs nothing. Along the edge the compositor sizes it (anchored to both neighbouring edges).
    readonly property real depth: Tokens.dockIconMax + Tokens.dockPadding * 2 + 58 + 220
    readonly property real gap: Tokens.dockBottomMargin          // shelf to screen edge
    readonly property real along: vertical ? height : width    // surface length along the Dock's axis
    color: "transparent"
    title: "shelf-dock"
    // The system's language is written right to left: Finder at the right end, the Trash at the left. A Dock at the side stays as it is.
    readonly property bool mirrored: !vertical && Application.layoutDirection === Qt.RightToLeft
    readonly property int way: mirrored ? -1 : 1
    LayoutMirroring.enabled: mirrored
    LayoutMirroring.childrenInherit: true
    visible: false

    // Magnification (5.2): quarter-cosine falloff over Tokens.dockMagnificationNeighbours icons, up to magnifiedMax.
    readonly property bool magnify: ShellSettings.dockMagnification
    // Pointer position along the Dock's axis in window coordinates (x for a bottom Dock, y for a side one), -1 = not
    // over the Dock. Name bubbles follow it too.
    property real hoverX: -1
    readonly property real pitch: iconSize + Tokens.dockSpacing
    // a section divider's cell plus its spacing: 0.46 x the tile (12-desktop-dock.png), scaled with Dock Size
    readonly property real sepPitch: Math.round(iconSize * Tokens.dockSeparatorPitch)

    // ---- sections: app run (pinned [+ running unpinned when recents are off]) | recents | separator | minimized
    // windows, Downloads, Trash. Tile indices count every tile left to right (top to bottom), separators excluded.
    readonly property int tileCount: items.length + recentItems.length + minimizedItems.length + 2
    readonly property int sepCount: recentItems.length > 0 ? 2 : 1
    function sepsBefore(t) {
        return (recentItems.length > 0 && t >= items.length ? 1 : 0) + (t >= items.length + recentItems.length ? 1 : 0)
    }
    readonly property real baseLength: tileCount * pitch - Tokens.dockSpacing + sepCount * sepPitch
    // Start of the first icon in the un-magnified layout, in window coordinates. Never derived from the live shelf
    // geometry: the shelf's length depends on the magnified sizes, so reading it here made a binding loop (Row polish
    // loop) and the icons oscillated while the pointer was still.
    readonly property real baseLeft: (along - baseLength) / 2
    // Magnification grows in when the pointer enters and collapses when it leaves (macOS) around the last pointer
    // position, instead of popping every icon between two sizes in one frame (read as flicker when brushing the
    // Dock's edge); in between, sizes follow the pointer 1:1 (no animation on the sizes themselves).
    property real magnifyX: 0
    onHoverXChanged: if (hoverX >= 0) magnifyX = hoverX
    property real magnifyAmount: hoverX >= 0 ? 1 : 0
    // ease-in-out both ways, in 165 ms and out 150 ms (measured, SPEC-desktop-motion.md 11); a re-entry mid-settle grows from where it is
    Behavior on magnifyAmount {
        id: magnifyRamp   // targetValue is set before the animation starts: pick in/out by where it's going
        MotionAnimation { role: magnifyRamp.targetValue > 0.5 ? "dockMagnifyIn" : "dockMagnifyOut"; curve: "easeInOut" }
    }
    function sizeAt(t) {
        if (!magnify || magnifyAmount <= 0) return iconSize
        const from = t * pitch + sepsBefore(t) * sepPitch + iconSize / 2
        const centre = baseLeft + (mirrored ? baseLength - from : from)
        const d = Math.abs((magnifyX - centre) / pitch)
        const n = Tokens.dockMagnificationNeighbours
        const f = d >= n ? 0 : Math.cos(Math.PI * d / (2 * n))   // measured: SPEC-desktop-motion.md 11
        return iconSize + (magnifiedMax - iconSize) * f * magnifyAmount
    }

    property FolderStack downloads: null   // the Downloads stack model, shared with the stack popup (Main.qml)
    // stack/menu requests, recents bookkeeping are handled by the Dock on the main screen only
    readonly property bool primary: !!dock.screen && dock.screen.name === MainScreen.name

    // Pinned items persist in ~/.config/shelf/shell.conf; app ids are XDG desktop ids, uninstalled ones are skipped.
    readonly property var pinned: ShellSettings.dockPins
    // Drag (5.2). The model never changes mid-drag (rebuilding the Repeater would destroy the delegate holding the
    // pointer grab); instead the other icons slide aside by one pitch and the order is committed on release.
    property string dragId: ""
    property int dragFrom: -1                    // index in `items` of the dragged app
    property int dragTo: -1                      // slot it would land in
    property point dragPos
    property bool removeArmed: false             // dragged out and held for 1 s: "Remove" is showing
    // dragged away from the shelf, off the screen edge's side
    readonly property bool dragOut: dragId !== "" && (
        edge === "left" ? dragPos.x > shelf.x + shelf.width + iconSize * 0.75
      : edge === "right" ? dragPos.x < shelf.x - iconSize * 0.75
      : dragPos.y < shelf.y - iconSize * 0.75)
    function shiftFor(i) {                       // visual offset of item i while dragging
        if (dragFrom < 0 || i === dragFrom) return 0
        if (dragOut) return i > dragFrom ? -pitch : 0          // the gap closes when the icon leaves
        if (dragFrom < dragTo && i > dragFrom && i <= dragTo) return -pitch
        if (dragTo < dragFrom && i >= dragTo && i < dragFrom) return pitch
        return 0
    }
    readonly property real tailShift: dragOut ? -pitch : 0    // everything after the app run while dragged out
    function dragMoved(item, pos) {
        if (dragId === "") {
            dragId = item.app.appId
            dragFrom = items.findIndex((x) => x.appId === dragId)
            dragTo = dragFrom
        }
        dragPos = pos
        if (dragOut) { if (!removeTimer.running && !removeArmed) removeTimer.start(); return }
        removeTimer.stop(); removeArmed = false
        // target slot over the pinned run only (running-but-unpinned apps sit after it); Finder stays first
        const lastPinned = items.reduce((n, x, i) => pinned.indexOf(x.appId) >= 0 ? i : n, 0)
        const a = vertical ? pos.y - shelf.y : mirrored ? shelf.x + shelf.width - pos.x : pos.x - shelf.x
        const slot = Math.round((a - Tokens.dockPadding - iconSize / 2) / pitch)
        dragTo = Math.max(1, Math.min(lastPinned, slot))
    }
    function dragEnded(item) {
        removeTimer.stop()
        const id = dragId
        if (removeArmed && id !== "org.shelf.finder") {
            puff.at = dragPos
            puff.restartPuff()
            ShellSettings.unpin(id)
        } else if (dragTo !== dragFrom && dragTo >= 0) {
            // translate the visual slot (index in items) into a position in the pin list
            const target = items[dragTo] ? items[dragTo].appId : ""
            const ps = pinned.filter((p) => p !== id)
            const at = ps.indexOf(target)
            ps.splice(at < 0 ? ps.length : (dragTo > dragFrom ? at + 1 : at), 0, id)
            ShellSettings.dockPins = ps
        }
        dragId = ""; dragFrom = -1; dragTo = -1; removeArmed = false
    }
    Timer { id: removeTimer; interval: 1000; onTriggered: dock.removeArmed = dock.dragOut }
    // Running apps: desktop ids of every mapped toplevel (WindowTracker), plus Finder which is always running.
    // Each entry keeps the raw Wayland app_id so a click can activate that app's windows.
    readonly property var runningApps: {
        AppsModel.count
        const out = [{ appId: "org.shelf.finder", wlId: "" }]
        for (const wl of WindowTracker.runningAppIds) {
            const a = AppsModel.windowApp(wl)
            out.push({ appId: a.appId || wl, wlId: wl, name: a.name || wl, icon: a.icon || wl })
        }
        return out
    }
    readonly property var runningIds: runningApps.map((r) => r.appId)
    function runningEntry(id) { return runningApps.find((r) => r.appId === id) }
    function appFor(id) {
        const r = runningEntry(id)
        if (r && r.wlId) return { appId: r.appId, name: r.name, icon: r.icon }
        const a = AppsModel.get(id)
        return a.appId ? a : null
    }
    readonly property bool showRecents: ShellSettings.dockShowRecents
    // the section after the pinned apps (DockLayout: running unpinned apps, plus recently quit ones up to 3)
    // Only ids that name an installed app count: test windows (org.qt-project.qml) and app ids recorded before they
    // mapped to their desktop entry (com.nousresearch.hermes -> hermes-desktop) must never take a recents slot.
    function knownApps(ids) {
        AppsModel.count  // re-evaluate on reload
        const out = []
        for (const id of ids) {
            const a = AppsModel.get(id).appId ? AppsModel.get(id) : AppsModel.forAppId(id)
            if (a && a.appId && !out.includes(a.appId)) out.push(a.appId)
        }
        return out
    }
    readonly property var recentIds: DockLayout.recentSection(knownApps(ShellSettings.dockRecents), runningIds, pinned, showRecents)
    readonly property var pinnedItems: {
        AppsModel.count  // re-evaluate on reload
        const out = []
        for (const id of pinned) {
            if (id === "apps") { out.push({ appId: "apps", name: "Apps", icon: "apps" }); continue }
            const a = AppsModel.get(id)
            if (a.appId) out.push(a)
        }
        return out
    }
    function itemsFor(ids) {
        const out = []
        for (const id of ids) { const a = appFor(id); if (a) out.push(a) }
        return out
    }
    // The app run (drag-reorderable over its pinned part). With recents off, running unpinned apps follow the
    // pinned ones without a separator, as on macOS.
    readonly property var items: showRecents ? pinnedItems : pinnedItems.concat(itemsFor(recentIds))
    readonly property var recentItems: showRecents ? itemsFor(recentIds) : []
    // Minimized windows get their own tiles unless Settings > Minimize windows into application icon is on.
    readonly property bool ownMinimizedTiles: !ShellSettings.dockMinimizeToApp
    readonly property var minimizedItems: {
        if (!ownMinimizedTiles) return []
        AppsModel.count
        const out = []
        for (const w of WindowTracker.minimizedWindows) {
            const a = AppsModel.windowApp(w.appId)
            out.push({ appId: "window:" + w.uuid, name: w.title || a.name || w.appId, icon: a.icon || w.appId, window: w })
        }
        return out
    }

    // When each minimized window's slot opened (ms): its thumbnail appears once the window has poured into it.
    property var slotTimes: ({})
    function slotOpenedAt(uuid) {
        const now = Date.now(), keep = {}
        for (const w of WindowTracker.minimizedWindows) keep[w.uuid] = slotTimes[w.uuid] || now
        slotTimes = keep
        return keep[uuid] || now
    }

    // ---- recent apps: the main-screen Dock records launches of unpinned apps (ShellSettings.dockRecents)
    property var lastRunning: []
    // deferred: runningIds is first evaluated inside the recentIds binding, and writing dockRecents from its change
    // handler right then made recentIds depend on itself ("Binding loop detected for property recentIds")
    onRunningIdsChanged: Qt.callLater(noteRecents)
    onPrimaryChanged: Qt.callLater(noteRecents)
    function noteRecents() {
        if (!primary) return
        const ids = runningIds.filter((id) => id !== "org.shelf.finder" && AppsModel.get(id).appId)
        const next = DockLayout.noteRunning(knownApps(ShellSettings.dockRecents), lastRunning, ids, pinned)
        if (JSON.stringify(next) !== JSON.stringify(ShellSettings.dockRecents)) ShellSettings.dockRecents = next
        lastRunning = ids
    }

    // ---- auto-hide (5.2, Opt+Cmd+D): the shelf slides off its edge and comes back when the pointer rests on the
    // edge (Tokens.dockAutohideRevealDelayMs). Menus, stacks and drags opened from the Dock keep it out.
    readonly property bool autohide: ShellSettings.dockAutohide
    property bool pointerRevealed: false
    property bool menuFromDock: false
    property bool stackFromDock: false
    readonly property bool keepOut: dragId !== "" || keyTile !== null || menuFromDock || (stackFromDock && ShellState.openStack !== "")
    readonly property bool revealed: !autohide || pointerRevealed || keepOut
    readonly property bool pointerIn: hoverZoneHandler.hovered || edgeHandler.hovered
    property real shownT: revealed ? 1 : 0   // 1 = on screen, 0 = slid off the edge
    Behavior on shownT { MotionAnimation { duration: Tokens.reduceMotion ? 0 : Tokens.dockAutohideSlideMs; curve: "easeInOut" } }
    onShownTChanged: syncBlur()
    // how far the shelf slides to hide; an attention hop lifts a hidden icon by as much
    readonly property real hideTravel: iconSize + Tokens.dockPadding * 2 + gap + Tokens.dockRunningDot
    onPointerInChanged: {
        if (pointerIn) hideTimer.stop()
        else { revealTimer.stop(); if (pointerRevealed) hideTimer.restart() }
    }
    onAutohideChanged: { pointerRevealed = false; applyZone(); syncBlur() }
    // a menu or stack from the Dock closed with the pointer elsewhere: slide away
    onKeepOutChanged: if (!keepOut && !pointerIn && pointerRevealed) hideTimer.restart()
    Timer { id: revealTimer; interval: Tokens.dockAutohideRevealDelayMs; onTriggered: dock.pointerRevealed = true }
    Timer { id: hideTimer; interval: Tokens.dockAutohideHideDelayMs; onTriggered: dock.pointerRevealed = dock.pointerIn }
    Connections {
        target: ShellState
        function onOpenMenuChanged() { if (ShellState.openMenu === "") dock.menuFromDock = false }
        function onOpenStackChanged() { if (ShellState.openStack === "") dock.stackFromDock = false }
    }

    // ---- surface placement
    function anchorsFor(e) {
        return e === "left" ? ["left", "top", "bottom"] : e === "right" ? ["right", "top", "bottom"] : ["bottom", "left", "right"]
    }
    // windows keep clear of the Dock unless it hides
    readonly property int zone: autohide ? 0 : Math.ceil(gap + (vertical ? shelf.width : shelf.height))
    onZoneChanged: applyZone()
    function applyZone() { LayerShell.setExclusiveZone(dock, zone) }
    // A new edge means a new surface shape: unmap, reconfigure, map again (Qt creates a fresh layer surface on show).
    function applyEdge() {
        visible = false
        const sw = screen ? screen.width : 1440, sh = screen ? screen.height : 900
        width = vertical ? depth : sw
        height = vertical ? sh - Tokens.menuBarHeight : depth
        hoverX = -1
        LayerShell.configure(dock, "shelf-dock", anchorsFor(edge), zone, "top", "none", {})
        visible = true
        syncBlur()
        targetsTimer.restart()
    }
    // the new surface exists only once it is mapped: send the minimize targets again a moment later
    Timer { id: targetsTimer; interval: 400; onTriggered: dock.updateMinimizeTargets() }
    onEdgeChanged: applyEdge()
    Component.onCompleted: applyEdge()
    // screen coordinates of the surface's top-left: it is anchored to the bottom (and left or right) screen edges
    readonly property real originX: edge === "right" ? (screen ? screen.width : 1440) - width : 0
    readonly property real originY: (screen ? screen.height : 900) - height

    // 5.2 right-click menu: window list, Options (Keep in Dock), Show All Windows, Hide, Quit / Open.
    function openMenuFor(item) {
        const a = item.app, run = item.running
        const items = []
        if (a.appId === "apps") return
        if (item.window) {   // a minimized window's tile
            showMenu([{ text: item.window.title || a.name, action: "activate-window:" + item.window.uuid }], item)
            return
        }
        if (a.appId === Menus.musicApp) items.push(...Menus.musicDock(Media.music))
        if (run && run.wlId) {
            for (const w of WindowTracker.windowsOf(run.wlId).filter((w) => !w.closed))
                items.push({ text: w.title || a.name, action: "activate-window:" + w.uuid, checked: false })
            if (items.length) items.push({ separator: true })
            const own = LauncherEntries.menu(a.appId)   // what the app itself puts there (Activity Monitor)
            if (own.length) items.push(...own, { separator: true })
        }
        items.push({ text: "Options", submenu: true, children: [
            { text: "Keep in Dock", checked: item.pinned,
              action: (item.pinned ? "unpin:" : "pin:") + a.appId, disabled: a.appId === "org.shelf.finder" },
            { text: "Open at Login", checked: AppsModel.opensAtLogin(a.appId),
              action: (AppsModel.opensAtLogin(a.appId) ? "login-off:" : "login-on:") + a.appId,
              disabled: a.appId === "org.shelf.finder" || !AppsModel.desktopFilePath(a.appId) },
            { separator: true },
            { text: "Show in Finder", action: "reveal-app:" + a.appId, disabled: !AppsModel.desktopFilePath(a.appId) } ] })
        items.push({ separator: true })
        if (run && run.wlId) {
            items.push({ text: "Show All Windows", action: "activate-app:" + run.wlId })
            // with Option held: Hide Others and Force Quit, as on macOS
            items.push({ text: "Hide", action: "hide-app:" + run.wlId, alt: { text: "Hide Others", action: "hide-others-of:" + run.wlId } })
            items.push({ text: "Quit", action: "quit-app:" + run.wlId, alt: { text: "Force Quit", action: "force-quit-app:" + run.wlId } })
        } else if (!run) {
            items.push({ text: "Open", action: "launch:" + a.appId })
        }
        showMenu(items, item)
    }
    // Trash's Dock menu on macOS: Open, then Empty Trash (which asks first)
    function openTrashMenu(item) {
        showMenu([ { text: "Open", action: "trash:open" }, { separator: true },
                   { text: "Empty Trash", action: "trash:empty", disabled: !ShellState.trashFull } ], item)
    }
    // Where popups attach to a tile, in screen coordinates: the tile's top centre on a bottom Dock, the shelf's outer
    // edge level with the tile's centre on a side Dock.
    function popupAnchor(item) {
        const pt = item.mapToItem(dock.contentItem, item.width / 2, item.height / 2)
        if (edge === "left") return Qt.point(originX + shelf.x + shelf.width, originY + pt.y)
        if (edge === "right") return Qt.point(originX + shelf.x, originY + pt.y)
        return Qt.point(originX + pt.x, originY + pt.y - item.height / 2)
    }
    function showMenu(items, item) {
        const p = popupAnchor(item)
        menuFromDock = true
        if (edge === "left") ShellState.openContextMenuBeside(items, p.x + 10, p.y, "right")
        else if (edge === "right") ShellState.openContextMenuBeside(items, p.x - 10, p.y, "left")
        else ShellState.openContextMenu(items, p.x, p.y - 10, true)
    }
    function openStack(id, item) {
        const p = popupAnchor(item)
        stackFromDock = true
        ShellState.openStackAt(id, p.x, p.y)
    }
    // A stack's Dock menu, in macOS's order: three titled choice groups, Options, Open "<folder>".
    function openStackMenu(item) {
        const s = item.stack, id = item.app.appId
        const group = (title, key, cur, choices) => [{ text: title, disabled: true, header: true }].concat(
            choices.map((c) => ({ text: c[1], checked: cur === c[0], indent: true, action: "stack:" + id + ":" + key + ":" + c[0] })))
        let items = []
        items = items.concat(group("Sort by", "sort", s.sortBy, [["name", "Name"], ["added", "Date Added"],
                             ["modified", "Date Modified"], ["created", "Date Created"], ["kind", "Kind"]]))
        items.push({ separator: true })
        items = items.concat(group("Display as", "display", s.displayAs, [["folder", "Folder"], ["stack", "Stack"]]))
        items.push({ separator: true })
        // Fan only rises from a bottom Dock
        items = items.concat(group("View content as", "view", s.viewAs, (vertical ? [] : [["fan", "Fan"]]).concat(
                             [["grid", "Grid"], ["list", "List"], ["automatic", "Automatic"]])))
        items.push({ separator: true })
        items.push({ text: "Options", submenu: true, children: [
            { text: "Remove from Dock", disabled: true },
            { text: "Show in Finder", action: "stack:" + id + ":open:" } ] })
        items.push({ separator: true })
        items.push({ text: "Open \u201c" + s.title + "\u201d", action: "stack:" + id + ":open:" })
        showMenu(items, item)
    }
    // ---- by keyboard (Ctrl+F3, as on macOS): the arrows along the edge go from tile to tile, Return or Space opens, the
    // arrow away from the edge shows the menu, Escape or Ctrl+F3 again gives the keyboard back.
    property Item keyTile: null
    onKeyTileChanged: if (keyTile === null) LayerShell.setKeyboard(dock, "none")   // also when the tile itself went
    function tiles() { return Array.from(grid.children).filter((c) => c.app !== undefined && c.visible) }
    function focusKeys(on) {
        if (on === (keyTile !== null)) return
        const list = on ? tiles() : []
        keyTile = list.find((t) => t.running && t.running.wlId === WindowTracker.activeAppId) || list[0] || null
        LayerShell.setKeyboard(dock, keyTile ? "exclusive" : "none")
        if (keyTile) { dock.requestActivate(); keyInput.forceActiveFocus() }
    }
    function stepKeys(by) {
        const list = tiles(), i = list.indexOf(keyTile)
        keyTile = list[(i + by + list.length) % list.length]
    }
    Item {
        id: keyInput
        Accessible.role: Accessible.ToolBar
        Accessible.name: "Dock"
        Keys.onPressed: (e) => {
            const along_ = dock.vertical ? [Qt.Key_Up, Qt.Key_Down] : dock.mirrored ? [Qt.Key_Right, Qt.Key_Left] : [Qt.Key_Left, Qt.Key_Right]
            const away = dock.edge === "left" ? Qt.Key_Right : dock.edge === "right" ? Qt.Key_Left : Qt.Key_Up
            const t = dock.keyTile
            e.accepted = true
            if (!t) return
            if (e.key === along_[0] || e.key === Qt.Key_Backtab) dock.stepKeys(-1)
            else if (e.key === along_[1] || e.key === Qt.Key_Tab) dock.stepKeys(1)
            else if (e.key === Qt.Key_Home) dock.keyTile = dock.tiles()[0]
            else if (e.key === Qt.Key_End) dock.keyTile = dock.tiles().slice(-1)[0]
            else if (e.key === Qt.Key_Escape) dock.focusKeys(false)
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) { dock.focusKeys(false); t.open(e.modifiers) }
            else if (e.key === away) { dock.focusKeys(false); t.contextMenu(t) }
            else if (e.text.length === 1 && e.text > " ") {   // the one whose name begins with what was typed ("te", not only "t")
                dock.typed = (typedAge.running ? dock.typed : "") + e.text.toLowerCase()
                typedAge.restart()
                const next = dock.tiles().find((x) => x.accessibleName.toLowerCase().startsWith(dock.typed))
                if (next) dock.keyTile = next
            }
        }
    }
    onActiveChanged: if (!active && keyTile) keyLost.restart()
    property string typed: ""
    Timer { id: typedAge; interval: 1000 }
    Timer { id: keyLost; interval: 50; onTriggered: if (!dock.active) dock.focusKeys(false) }   // something else took the keyboard
    Connections {
        target: ShellState
        function onDockFocusRequested() { dock.focusKeys(dock.primary && dock.keyTile === null) }
        function onStackRequested(id) {
            if (id === "downloads" && dock.primary) dock.openStack(id, downloadsTile)
        }
        function onDockMenuRequested(appId) {
            if (appId === "downloads") { if (dock.primary) dock.openStackMenu(downloadsTile); return }
            if (appId === "trash") { if (dock.primary) dock.openTrashMenu(trashTile); return }
            for (const r of [rep, recentRep])
                for (let i = 0; i < r.count; ++i)
                    if (r.itemAt(i).app.appId === appId) { dock.openMenuFor(r.itemAt(i)); return }
            console.warn("DockMenu: no item", appId)
        }
    }

    // ---- minimize targets: KWin's Magic Lamp / Scale animate a window into its Dock tile (org_kde_plasma_window
    // set_minimized_geometry, relative to this surface). Own tiles: a minimized window's tile, or the slot the next
    // minimized window will take; into the app icon: the app's tile. Computed from the un-magnified layout.
    function tileRect(count, index, sepsBefore) {
        return DockLayout.tileRect(edge, width, height, count, index, iconSize, Tokens.dockSpacing,
                                   Tokens.dockPadding + gap, sepCount * sepPitch, sepsBefore * sepPitch)
    }
    function updateMinimizeTargets() {
        if (!visible || width <= 0 || height <= 0) return
        const a = items.length, r = recentItems.length, m = minimizedItems.length
        for (const w of WindowTracker.allWindows()) {
            // every screen has a Dock: a window goes into the one on its own screen
            if (w.screen === "" ? !primary : w.screen !== dock.screen.name) continue
            let rect = null
            if (ownMinimizedTiles) {
                const mi = minimizedItems.findIndex((x) => x.window.uuid === w.uuid)
                // the next minimized window's tile appears after the others: the Dock grows by one tile
                rect = mi >= 0 ? tileRect(tileCount, a + r + mi, sepCount) : tileRect(tileCount + 1, a + r + m, sepCount)
            } else {
                const id = AppsModel.forAppId(w.appId).appId || w.appId
                const ai = items.findIndex((x) => x.appId === id)
                const ri = recentItems.findIndex((x) => x.appId === id)
                if (ai >= 0) rect = tileRect(tileCount, ai, 0)
                else if (ri >= 0) rect = tileRect(tileCount, a + ri, 1)
            }
            // a hidden Dock has its slots just off the edge: the window pours into the edge itself
            if (rect && autohide && !revealed)
                rect = edge === "left" ? Qt.rect(0, rect.y, 1, rect.height) : edge === "right" ? Qt.rect(width - 1, rect.y, 1, rect.height)
                     : Qt.rect(rect.x, height - 1, rect.width, 1)
            if (rect) WindowTracker.setMinimizedGeometry(w.uuid, dock, rect)
        }
    }
    function scheduleMinimizeTargets() { Qt.callLater(dock.updateMinimizeTargets) }
    onTileCountChanged: scheduleMinimizeTargets()
    onItemsChanged: scheduleMinimizeTargets()
    onRecentItemsChanged: scheduleMinimizeTargets()
    onIconSizeChanged: scheduleMinimizeTargets()
    onWidthChanged: { scheduleMinimizeTargets(); syncBlur() }
    onHeightChanged: { scheduleMinimizeTargets(); syncBlur() }
    onOwnMinimizedTilesChanged: scheduleMinimizeTargets()
    Connections {
        target: WindowTracker
        function onRowsInserted() { dock.scheduleMinimizeTargets() }
        function onRunningChanged() { dock.scheduleMinimizeTargets() }
        function onWindowScreensChanged() { dock.scheduleMinimizeTargets() }
        function onMinimizedChanged() {
            dock.scheduleMinimizeTargets()
            if (!dock.primary || !dock.ownMinimizedTiles) return
            // thumbnails: KWin renders each newly minimized window once (shared by every screen's Dock)
            const ids = WindowTracker.minimizedWindows.map((w) => w.uuid)
            WindowThumbs.retain(ids)
            for (const id of ids)
                if (!WindowThumbs.has(id)) WindowThumbs.capture(id)
        }
    }

    // Coalesced to one region update per event-loop pass: x, width and height all change together while magnifying.
    function syncBlur() { Qt.callLater(dock.applyRegions) }
    function applyRegions() {
        // Hidden: no glass. An empty region would mean "the whole surface" to shelf-glass (Shelf surfaces without a
        // region are glass all over), so keep one pixel in the corner on the screen edge instead.
        if (shownT <= 0 || covered) LayerShell.setBlurRect(dock, edge === "right" ? width - 1 : 0, height - 1, 1, 1)
        else LayerShell.setBlurRect(dock, shelf.x, shelf.y, shelf.width, shelf.height)
        const t = Tokens.dockAutohideTrigger
        if (!revealed && shownT <= 0) {
            // hidden: only a thin strip along the screen edge, as long as the Dock, watches for the pointer
            if (edge === "left") LayerShell.setInputRect(dock, 0, shelf.y, t, shelf.height)
            else if (edge === "right") LayerShell.setInputRect(dock, width - t, shelf.y, t, shelf.height)
            else LayerShell.setInputRect(dock, shelf.x, height - t, shelf.width, t)
            return
        }
        // the shelf, the band magnified icons grow into, and the gap down to the screen edge (Fitts: the edge pixel
        // still hits the Dock)
        // Where the hover zone sits at rest (not slid towards the edge): constant while the shelf slides in/out
        // during auto-hide, so the region isn't re-committed every frame either (see below).
        const p = hoverZone.mapToItem(dock.contentItem, 0, 0), h = shelf.hideOffset
        const z = Qt.point(edge === "left" ? p.x + h : edge === "right" ? p.x - h : p.x, vertical ? p.y : p.y - h)
        if (magnifyBand > 0 && dragId === "") {
            // Magnifying: the farthest the shelf can grow (the cosine bump adds at most (magnified - icon) x
            // (neighbours x 4 / pi + 1) to its length, half on each side) instead of the shelf itself. The input region is
            // a surface commit of its own outside the frame (Qt Wayland setMask); changing it every frame next to
            // the per-frame glass region held the Dock at ~75 fps on the 200 Hz screen. Constant = no commits.
            const ext = Math.ceil((magnifiedMax - iconSize) * (Tokens.dockMagnificationNeighbours * 4 / Math.PI + 1) / 2)
            const rest = Math.ceil(baseLength + 2 * Tokens.dockPadding)
            const start = Math.floor((along - rest) / 2) - ext
            if (vertical) LayerShell.setInputRect(dock, z.x, start, hoverZone.width, rest + 2 * ext)
            else LayerShell.setInputRect(dock, start, z.y, rest + 2 * ext, hoverZone.height)
            return
        }
        LayerShell.setInputRect(dock, z.x, z.y, hoverZone.width, hoverZone.height)
    }
    // extra input depth beyond the shelf while magnified icons stick out of it
    readonly property real magnifyBand: magnify && (hoverX >= 0 || magnifyAmount > 0) ? magnifiedMax - iconSize : 0
    onMagnifyBandChanged: syncBlur()
    onRevealedChanged: { syncBlur(); scheduleMinimizeTargets() }

    // hidden Dock: the edge strip that brings it back
    Item {
        id: edgeStrip
        visible: dock.autohide   // stays hovered while the shelf slides in under the pointer
        x: dock.edge === "right" ? dock.width - width : dock.vertical ? 0 : shelf.x
        y: dock.vertical ? shelf.y : dock.height - height
        width: dock.vertical ? Tokens.dockAutohideTrigger : shelf.width
        height: dock.vertical ? shelf.height : Tokens.dockAutohideTrigger
        HoverHandler {
            id: edgeHandler
            onHoveredChanged: if (hovered && !dock.revealed) revealTimer.restart()
        }
    }

    Item {
        id: shelf
        readonly property real thickness: dock.iconSize + Tokens.dockPadding * 2
        // shrinks while an icon is dragged out
        readonly property real length: (dock.vertical ? grid.height : grid.width) + Tokens.dockPadding * 2 - (dock.dragOut ? dock.pitch : 0)
        // how far it has slid towards (past) its edge while auto-hiding
        readonly property real hideOffset: (1 - dock.shownT) * dock.hideTravel
        width: dock.vertical ? thickness : length
        height: dock.vertical ? length : thickness
        x: dock.edge === "left" ? dock.gap - hideOffset
         : dock.edge === "right" ? dock.width - dock.gap - width + hideOffset
         : Math.round((dock.width - width) / 2)   // whole pixels: the magnified row's sub-pixel width wobble shimmered every icon
        y: dock.vertical ? Math.round((dock.height - height) / 2) : dock.height - dock.gap - height + hideOffset
        onXChanged: dock.syncBlur()
        onYChanged: dock.syncBlur()
        onWidthChanged: dock.syncBlur()
        onHeightChanged: dock.syncBlur()
        // Only the drag-out gap animates. Magnification already moves the icons every frame; a Behavior on the length
        // restarted a 160 ms animation per frame, so the glass trailed the icons and wobbled.
        Behavior on width { enabled: dock.dragId !== "" && !dock.vertical; MotionAnimation { role: "reorder"; curve: "easeOut" } }
        Behavior on height { enabled: dock.dragId !== "" && dock.vertical; MotionAnimation { role: "reorder"; curve: "easeOut" } }
        // Hover zone: the shelf plus, while magnifying, the band the magnified icons grow into, and the gap to the
        // screen edge. Without the band the pointer left the shelf when it touched the top of a grown icon,
        // magnification collapsed, the icon shrank back under the pointer and the Dock pumped.
        Item {
            id: hoverZone
            z: 100           // above the icons: their hover MouseAreas would otherwise keep hover from reaching it
            readonly property real band: dock.magnifyBand
            x: dock.edge === "left" ? -dock.gap : dock.edge === "right" ? -band : 0
            y: dock.vertical ? 0 : -band
            width: parent.width + (dock.vertical ? band + dock.gap : 0)
            height: parent.height + (dock.vertical ? 0 : band + dock.gap)
            onXChanged: dock.syncBlur()
            onYChanged: dock.syncBlur()
            onWidthChanged: dock.syncBlur()
            onHeightChanged: dock.syncBlur()
            HoverHandler {
                id: hoverZoneHandler
                onPointChanged: dock.hoverX = hovered ? (dock.vertical ? point.scenePosition.y : point.scenePosition.x) : -1
                onHoveredChanged: if (!hovered) dock.hoverX = -1
            }
        }

        Capsule {
            anchors.fill: parent
            radius: Tokens.dockRadius
            // Golden Gate dock is the clearest glass in the system: low tint, bright rim
            tint: Qt.rgba(Tokens.dockTint.r, Tokens.dockTint.g, Tokens.dockTint.b,
                          Tokens.reduceTransparency ? Tokens.dockReducedTintAlpha
                                                    : Tokens.dockTint.a + Tokens.dockTintAlphaRange * Tokens.glassOpacity)
            border.color: Tokens.dockRim
        }

        // Icons grow away from the screen edge when magnified: aligned to the shelf's edge side.
        Grid {
            id: grid
            columns: dock.vertical ? 1 : -1
            rows: dock.vertical ? -1 : 1
            spacing: Tokens.dockSpacing
            verticalItemAlignment: Grid.AlignBottom
            horizontalItemAlignment: dock.edge === "right" ? Grid.AlignRight : Grid.AlignLeft
            x: dock.edge === "right" ? shelf.width - Tokens.dockPadding - width : Tokens.dockPadding
            y: dock.vertical ? Tokens.dockPadding : shelf.height - Tokens.dockPadding - height

            Repeater {
                id: rep
                model: dock.items
                DockItem {
                    required property var modelData
                    required property int index
                    app: modelData
                    edge: dock.edge
                    size: dock.sizeAt(index)
                    maxSize: dock.magnifiedMax
                    running: dock.runningEntry(modelData.appId) || null
                    pinned: dock.pinned.indexOf(modelData.appId) >= 0
                    draggable: pinned && modelData.appId !== "org.shelf.finder"
                    bubbleParent: dock.contentItem; host: dock
                    transform: Translate {
                        x: dock.vertical ? 0 : dock.way * dock.shiftFor(index); y: dock.vertical ? dock.shiftFor(index) : 0
                        Behavior on x { MotionAnimation { role: "reorder"; curve: "easeOut" } }
                        Behavior on y { MotionAnimation { role: "reorder"; curve: "easeOut" } }
                    }
                    onDragMoved: (item, pos) => dock.dragMoved(item, pos)
                    onDragEnded: (item) => dock.dragEnded(item)
                    onContextMenu: (item) => dock.openMenuFor(item)
                }
            }
            DockSeparator { visible: dock.recentItems.length > 0; host: dock }
            Repeater {   // recent apps (5.2): running unpinned apps and up to 3 recently used ones
                id: recentRep
                model: dock.recentItems
                DockItem {
                    required property var modelData
                    required property int index
                    app: modelData
                    edge: dock.edge
                    size: dock.sizeAt(dock.items.length + index)
                    maxSize: dock.magnifiedMax
                    running: dock.runningEntry(modelData.appId) || null
                    bubbleParent: dock.contentItem; host: dock
                    transform: Translate { x: dock.vertical ? 0 : dock.way * dock.tailShift; y: dock.vertical ? dock.tailShift : 0 }
                    onContextMenu: (item) => dock.openMenuFor(item)
                }
            }
            DockSeparator { host: dock }
            Repeater {   // minimized windows, in the order they were minimized
                id: minRep
                model: dock.minimizedItems
                DockItem {
                    required property var modelData
                    required property int index
                    app: modelData
                    window: modelData.window
                    edge: dock.edge
                    size: dock.sizeAt(dock.items.length + dock.recentItems.length + index)
                    maxSize: dock.magnifiedMax
                    bubbleParent: dock.contentItem; host: dock
                    transform: Translate { x: dock.vertical ? 0 : dock.way * dock.tailShift; y: dock.vertical ? dock.tailShift : 0 }
                    onContextMenu: (item) => dock.openMenuFor(item)
                }
            }
            DockItem { id: downloadsTile
                       readonly property int tile: dock.tileCount - 2
                       app: ({ appId: "downloads", name: "Downloads", icon: "downloads-stack" }); size: dock.sizeAt(tile); maxSize: dock.magnifiedMax
                       edge: dock.edge
                       stack: dock.downloads
                       onStackClicked: (item) => dock.openStack("downloads", item)
                       onContextMenu: (item) => dock.openStackMenu(item)
                       transform: Translate { x: dock.vertical ? 0 : dock.way * dock.tailShift; y: dock.vertical ? dock.tailShift : 0 }
                       bubbleParent: dock.contentItem; host: dock }
            DockItem { id: trashTile
                       app: ({ appId: "trash", name: "Trash", icon: ShellState.trashFull ? "trash-full" : "trash-empty" })
                       size: dock.sizeAt(dock.tileCount - 1); maxSize: dock.magnifiedMax
                       edge: dock.edge
                       onContextMenu: (item) => dock.openTrashMenu(item)
                       transform: Translate { x: dock.vertical ? 0 : dock.way * dock.tailShift; y: dock.vertical ? dock.tailShift : 0 }
                       bubbleParent: dock.contentItem; host: dock }
        }
    }

    // drag ghost under the pointer, "Remove" once armed
    AppIcon {
        id: ghost
        glass: true
        visible: dock.dragId !== ""
        name: { const a = dock.items.find((x) => x.appId === dock.dragId); return a ? a.icon : "" }
        size: dock.iconSize
        x: dock.dragPos.x - size / 2
        y: dock.dragPos.y - size / 2
        opacity: dock.removeArmed ? 0.6 : 1
        z: 100
    }
    Loader { z: 101; active: dock.removeArmed; sourceComponent: removeLabel }
    Component { id: removeLabel; Rectangle {
        x: ghost.x + (ghost.width - width) / 2
        y: ghost.y - height - 6
        width: rm.implicitWidth + 16; height: 22; radius: 6
        color: Qt.rgba(0.12, 0.12, 0.13, 0.85)
        Text { id: rm; anchors.centerIn: parent; text: "Remove"; color: "white"; font: Tokens.bodyFont }
    } }
    // the "poof": a few puffs expanding and fading where the icon was dropped
    Item {
        id: puff
        property point at
        x: at.x; y: at.y; z: 102
        visible: puffAnim.running
        function restartPuff() { puffAnim.restart() }
        property real t: 0
        MotionAnimation on t { id: puffAnim; running: false; from: 0; to: 1; duration: Tokens.dockPuffDuration; curve: "easeOut" }
        Repeater {
            model: 5
            Rectangle {
                required property int index
                readonly property real ang: index * 2 * Math.PI / 5
                width: 18 + 22 * puff.t; height: width; radius: width / 2
                x: Math.cos(ang) * 22 * puff.t - width / 2
                y: Math.sin(ang) * 22 * puff.t - height / 2
                color: "white"
                opacity: 0.85 * (1 - puff.t)
            }
        }
    }
}
