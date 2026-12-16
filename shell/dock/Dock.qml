import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Dock (IDEA.md 5.2). Golden Gate: a very clear glass shelf (ref 03; Low End Mac: "way more transparent vs
// Tahoe"), pinned apps | separator | Downloads stack + Trash, running dots, name bubble on hover, launch bounce.
// The surface is taller than the shelf (bubble + bounce room); glass covers only the shelf via setBlurRect.
Window {
    id: dock
    // System Settings > Desktop & Dock > Size / Magnification (0 = token default)
    readonly property real iconSize: ShellSettings.dockSize > 0
        ? Math.max(Tokens.dockIconMin, Math.min(Tokens.dockIconMax, ShellSettings.dockSize)) : Tokens.dockIconSize
    readonly property real magnifiedMax: Math.max(iconSize, ShellSettings.dockMagnifiedSize > 0
        ? Math.min(Tokens.dockIconMax, ShellSettings.dockMagnifiedSize) : Tokens.dockMagnifiedMax)
    // Room above the shelf: name bubble (26 + 12 gap) + launch bounce, the magnified icons, and the drag-out area.
    // The surface is sized for the largest Dock (icon max, fully magnified, dragging) and never changes: a layer
    // surface resize is a configure round trip, and resizing it on every Size-slider step, drag start or
    // magnification toggle made the Dock flash. Input is clipped to the shelf, so the extra area costs nothing.
    readonly property real headroom: height - shelf.height
    width: screen ? screen.width : 1440
    height: Tokens.dockIconMax + Tokens.dockPadding * 2 + 58 + 220

    // Magnification (5.2): cosine falloff over Tokens.dockMagnificationNeighbours icons, up to magnifiedMax.
    readonly property bool magnify: ShellSettings.dockMagnification
    property real hoverX: -1                     // pointer x in window coordinates, -1 = not over the Dock
    readonly property real pitch: iconSize + Tokens.dockSpacing
    // Left edge of the first icon in the un-magnified layout, in window coordinates. Never derived from the live shelf
    // geometry: the shelf's width depends on the magnified sizes, so reading it here made a binding loop (Row polish
    // loop) and the icons oscillated while the pointer was still.
    readonly property real baseLeft: (width - baseWidth) / 2
    // How magnified the Dock is, 0..1. It ramps instead of switching, so entering/leaving the Dock (or brushing its
    // top edge) grows and settles the icons rather than popping every icon between two sizes in one frame.
    // While it settles back the bump stays where the pointer left (lastHoverX).
    property real lastHoverX: -1
    onHoverXChanged: if (hoverX >= 0) lastHoverX = hoverX
    property real magnifyAmount: magnify && hoverX >= 0 ? 1 : 0
    Behavior on magnifyAmount {
        NumberAnimation {
            duration: dock.magnifyAmount < 0.5 ? Tokens.dockMagnifyInMs : Tokens.dockMagnifyOutMs
            easing.type: Easing.OutCubic
        }
    }
    function sizeAt(i) {
        if (!magnify || magnifyAmount <= 0 || lastHoverX < 0) return iconSize
        const d = Math.abs((lastHoverX - baseLeft) / pitch - (i + 0.5))
        const n = Tokens.dockMagnificationNeighbours
        const f = d >= n ? 0 : (Math.cos(Math.PI * d / n) + 1) / 2
        return iconSize + (magnifiedMax - iconSize) * f * magnifyAmount
    }
    readonly property real baseWidth: (items.length + 2) * pitch - Tokens.dockSpacing + 1 + Tokens.dockSpacing
    color: "transparent"
    title: "shelf-dock"
    visible: false

    property FolderStack downloads: null
    // stack/menu requests are handled by the Dock on the primary screen only
    readonly property bool primary: !!dock.screen && dock.screen.name === MainScreen.name   // the Downloads stack model, shared with the stack popup (Main.qml)

    // Pinned items persist in ~/.config/shelf/shell.conf; app ids are XDG desktop ids, uninstalled ones are skipped.
    readonly property var pinned: ShellSettings.dockPins
    // Drag (5.2). The model never changes mid-drag (rebuilding the Repeater would destroy the delegate holding the
    // pointer grab); instead the other icons slide aside by one pitch and the order is committed on release.
    property string dragId: ""
    property int dragFrom: -1                    // index in `items` of the dragged app
    property int dragTo: -1                      // slot it would land in
    property point dragPos
    property bool removeArmed: false             // dragged out and held for 1 s: "Remove" is showing
    readonly property bool dragOut: dragId !== "" && dragPos.y < shelf.y - iconSize * 0.75
    function shiftFor(i) {                       // visual offset of item i while dragging
        if (dragFrom < 0 || i === dragFrom) return 0
        if (dragOut) return i > dragFrom ? -pitch : 0          // the gap closes when the icon leaves
        if (dragFrom < dragTo && i > dragFrom && i <= dragTo) return -pitch
        if (dragTo < dragFrom && i >= dragTo && i < dragFrom) return pitch
        return 0
    }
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
        const slot = Math.round((pos.x - shelf.x - Tokens.dockPadding - iconSize / 2) / pitch)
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
            const a = AppsModel.forAppId(wl)
            out.push({ appId: a.appId || wl, wlId: wl, name: a.name || wl, icon: a.icon || wl })
        }
        return out
    }
    function runningEntry(id) { return runningApps.find((r) => r.appId === id) }
    // Pinned apps, then running apps that aren't pinned (5.2 "recent apps" section, minus persistence for now).
    readonly property var items: {
        AppsModel.count  // re-evaluate on reload
        const out = []
        for (const id of pinned) {
            if (id === "apps") { out.push({ appId: "apps", name: "Apps", icon: "apps" }); continue }
            const a = AppsModel.get(id)
            if (a.appId) out.push(a)
        }
        for (const r of runningApps)
            if (!out.some((o) => o.appId === r.appId)) out.push({ appId: r.appId, name: r.name, icon: r.icon })
        return out
    }

    Component.onCompleted: {
        LayerShell.configure(dock, "shelf-dock", ["bottom"], Tokens.dockBottomMargin + shelf.height, "top", "none",
                             { bottom: Tokens.dockBottomMargin })
        visible = true
        syncBlur()
    }
    // 5.2 right-click menu: window list, Options (Keep in Dock), Show All Windows, Hide, Quit / Open.
    function openMenuFor(item) {
        const a = item.app, run = item.running
        const items = []
        if (a.appId === "apps") return
        if (run && run.wlId) {
            for (const w of WindowTracker.windowsOf(run.wlId))
                items.push({ text: w.title || a.name, action: "activate-window:" + w.uuid, checked: false })
            if (items.length) items.push({ separator: true })
        }
        items.push({ text: "Options", submenu: true, children: [
            { text: "Keep in Dock", checked: item.pinned,
              action: (item.pinned ? "unpin:" : "pin:") + a.appId, disabled: a.appId === "org.shelf.finder" },
            { text: "Open at Login", disabled: true },
            { separator: true },
            { text: "Show in Finder", disabled: true } ] })
        items.push({ separator: true })
        if (run && run.wlId) {
            items.push({ text: "Show All Windows", action: "activate-app:" + run.wlId })
            items.push({ text: "Hide", action: "hide-app:" + run.wlId })
            items.push({ text: "Quit", action: "quit-app:" + run.wlId })
        } else if (!run) {
            items.push({ text: "Open", action: "launch:" + a.appId })
        }
        const p = screenTop(item)
        ShellState.openContextMenu(items, p.x, p.y - 10, true)
    }
    // Trash's Dock menu on macOS: Open, then Empty Trash (which asks first)
    function openTrashMenu(item) {
        const p = screenTop(item)
        ShellState.openContextMenu([ { text: "Open", action: "trash:open" }, { separator: true },
                                     { text: "Empty Trash", action: "trash:empty", disabled: !ShellState.trashFull } ],
                                   p.x, p.y - 10, true)
    }
    // screen coords of an icon's top centre: the Dock is centred and anchored to the bottom edge
    function screenTop(item) {
        const pt = item.mapToItem(dock.contentItem, item.width / 2, 0)
        const sw = dock.screen ? dock.screen.width : 1440, sh = dock.screen ? dock.screen.height : 900
        return Qt.point((sw - dock.width) / 2 + pt.x, sh - Tokens.dockBottomMargin - dock.height + pt.y)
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
        items = items.concat(group("View content as", "view", s.viewAs, [["fan", "Fan"], ["grid", "Grid"],
                             ["list", "List"], ["automatic", "Automatic"]]))
        items.push({ separator: true })
        items.push({ text: "Options", submenu: true, children: [
            { text: "Remove from Dock", disabled: true },
            { text: "Show in Finder", action: "stack:" + id + ":open:" } ] })
        items.push({ separator: true })
        items.push({ text: "Open \u201c" + s.title + "\u201d", action: "stack:" + id + ":open:" })
        const p = screenTop(item)
        ShellState.openContextMenu(items, p.x, p.y - 10, true)
    }
    Connections {
        target: ShellState
        function onStackRequested(id) {
            if (id === "downloads" && dock.primary) {
                const p = dock.screenTop(downloadsTile)
                ShellState.openStackAt(id, p.x, p.y)
            }
        }
        function onDockMenuRequested(appId) {
            if (appId === "downloads") { if (dock.primary) dock.openStackMenu(downloadsTile); return }
            if (appId === "trash") { if (dock.primary) dock.openTrashMenu(trashTile); return }
            for (let i = 0; i < rep.count; ++i)
                if (rep.itemAt(i).app.appId === appId) { dock.openMenuFor(rep.itemAt(i)); return }
            console.warn("DockMenu: no item", appId)
        }
    }
    // Coalesced to one region update per event-loop pass: x, width and height all change together while magnifying.
    function syncBlur() { Qt.callLater(dock.applyRegions) }
    function applyRegions() {
        LayerShell.setBlurRect(dock, shelf.x, shelf.y, shelf.width, shelf.height)
        LayerShell.setInputRect(dock, shelf.x, shelf.y - magnifyBand, shelf.width, shelf.height + magnifyBand)
    }
    // extra input height above the shelf while magnified icons stick out of it
    readonly property real magnifyBand: magnify && (hoverX >= 0 || magnifyAmount > 0) ? magnifiedMax - iconSize : 0
    onMagnifyBandChanged: syncBlur()
    onWidthChanged: syncBlur()

    Item {
        id: shelf
        // whole pixels: the magnified row's width wobbles by fractions of a pixel as the pointer moves (float sums),
        // and a half-pixel shift of the whole Dock every frame shimmered every icon
        x: Math.round((dock.width - width) / 2)
        y: dock.height - height
        onXChanged: dock.syncBlur()
        onYChanged: dock.syncBlur()
        onWidthChanged: dock.syncBlur()
        onHeightChanged: { dock.syncBlur(); LayerShell.setExclusiveZone(dock, Tokens.dockBottomMargin + height) }
        width: row.width + Tokens.dockPadding * 2 - (dock.dragOut ? dock.pitch : 0)   // shrinks while an icon is dragged out
        // Only the drag-out gap animates. Magnification already moves the row every frame; a Behavior here restarted
        // a 160 ms animation per frame, so the glass trailed the icons and wobbled.
        Behavior on width { enabled: dock.dragId !== ""; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        height: dock.iconSize + Tokens.dockPadding * 2
        // Hover zone: the shelf plus, while magnifying, the band the magnified icons grow into. Without it the
        // pointer left the shelf when it touched the top of a grown icon, magnification collapsed, the icon shrank
        // back under the pointer and the Dock pumped.
        Item {
            id: hoverZone
            z: 100           // above the icons: their hover MouseAreas would otherwise keep hover from reaching it
            y: -dock.magnifyBand
            width: parent.width
            height: parent.height + dock.magnifyBand
            HoverHandler {
                onPointChanged: dock.hoverX = hovered ? point.scenePosition.x : -1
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

        Row {
            id: row
            x: Tokens.dockPadding
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Tokens.dockPadding      // icons grow upward when magnified
            spacing: Tokens.dockSpacing
            Repeater {
                id: rep
                model: dock.items
                DockItem {
                    required property var modelData
                    required property int index
                    app: modelData
                    size: dock.sizeAt(index)
                    maxSize: dock.magnifiedMax
                    anchors.bottom: parent ? parent.bottom : undefined
                    running: dock.runningEntry(modelData.appId) || null
                    pinned: dock.pinned.indexOf(modelData.appId) >= 0
                    draggable: pinned && modelData.appId !== "org.shelf.finder"
                    bubbleParent: dock.contentItem; host: dock
                    transform: Translate { x: dock.shiftFor(index); Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } } }
                    onDragMoved: (item, pos) => dock.dragMoved(item, pos)
                    onDragEnded: (item) => dock.dragEnded(item)
                    onContextMenu: (item) => dock.openMenuFor(item)
                }
            }
            Rectangle {   // separator
                transform: Translate { x: dock.dragOut ? -dock.pitch : 0; Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } } }
                width: 1
                height: dock.iconSize * 0.82
                anchors.bottom: parent.bottom
                anchors.bottomMargin: dock.iconSize * 0.09
                color: Qt.rgba(1, 1, 1, 0.35)
            }
            DockItem { id: downloadsTile
                       app: ({ appId: "downloads", name: "Downloads", icon: "downloads-stack" }); size: dock.sizeAt(rep.count); maxSize: dock.magnifiedMax
                       stack: dock.downloads
                       onStackClicked: (item) => { const p = dock.screenTop(item); ShellState.openStackAt("downloads", p.x, p.y) }
                       onContextMenu: (item) => dock.openStackMenu(item)
                       transform: Translate { x: dock.dragOut ? -dock.pitch : 0; Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } } }
                       anchors.bottom: parent.bottom; bubbleParent: dock.contentItem; host: dock }
            DockItem { id: trashTile
                       app: ({ appId: "trash", name: "Trash", icon: ShellState.trashFull ? "trash-full" : "trash-empty" })
                       size: dock.sizeAt(rep.count + 1); maxSize: dock.magnifiedMax
                       onContextMenu: (item) => dock.openTrashMenu(item)
                       transform: Translate { x: dock.dragOut ? -dock.pitch : 0; Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } } }
                       anchors.bottom: parent.bottom; bubbleParent: dock.contentItem; host: dock }
        }
    }

    // drag ghost under the pointer, "Remove" once armed
    AppIcon {
        id: ghost
        visible: dock.dragId !== ""
        name: { const a = dock.items.find((x) => x.appId === dock.dragId); return a ? a.icon : "" }
        size: dock.iconSize
        x: dock.dragPos.x - size / 2
        y: dock.dragPos.y - size / 2
        opacity: dock.removeArmed ? 0.6 : 1
        z: 100
    }
    Rectangle {
        visible: dock.removeArmed
        x: ghost.x + (ghost.width - width) / 2
        y: ghost.y - height - 6
        width: rm.implicitWidth + 16; height: 22; radius: 6
        color: Qt.rgba(0.12, 0.12, 0.13, 0.85)
        z: 101
        Text { id: rm; anchors.centerIn: parent; text: "Remove"; color: "white"; font: Tokens.bodyFont }
    }
    // the "poof": a few puffs expanding and fading where the icon was dropped
    Item {
        id: puff
        property point at
        x: at.x; y: at.y; z: 102
        visible: puffAnim.running
        function restartPuff() { puffAnim.restart() }
        property real t: 0
        NumberAnimation on t { id: puffAnim; running: false; from: 0; to: 1; duration: 350; easing.type: Easing.OutCubic }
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
