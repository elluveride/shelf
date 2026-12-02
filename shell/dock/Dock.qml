import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Dock (IDEA.md 5.2). Golden Gate: a very clear glass shelf (ref 03; Low End Mac: "way more transparent vs
// Tahoe"), pinned apps | separator | Downloads stack + Trash, running dots, name bubble on hover, launch bounce.
// The surface is taller than the shelf (bubble + bounce room); glass covers only the shelf via setBlurRect.
Window {
    id: dock
    readonly property real iconSize: Tokens.dockIconSize
    // name bubble (26 + 12 gap) + launch bounce; with magnification also the extra icon height
    readonly property real headroom: 58 + (magnify ? Tokens.dockMagnifiedMax - iconSize : 0)
    // Full screen width so magnification never resizes the layer surface; input is clipped to the shelf.
    width: screen ? screen.width : 1440
    height: shelf.height + headroom

    // Magnification (5.2): cosine falloff over Tokens.dockMagnificationNeighbours icons, up to dockMagnifiedMax.
    readonly property bool magnify: ShellSettings.dockMagnification
    property real hoverX: -1                     // pointer x in shelf coordinates, -1 = not over the Dock
    readonly property real pitch: iconSize + Tokens.dockSpacing
    function sizeAt(i) {
        if (!magnify || hoverX < 0) return iconSize
        // positions in the un-magnified layout (the shelf stays centred, so this tracks the pointer well)
        const baseLeft = (shelf.width - baseWidth) / 2 + Tokens.dockPadding
        const d = Math.abs((hoverX - baseLeft) / pitch - (i + 0.5))
        const n = Tokens.dockMagnificationNeighbours
        const f = d >= n ? 0 : (Math.cos(Math.PI * d / n) + 1) / 2
        return iconSize + (Tokens.dockMagnifiedMax - iconSize) * f
    }
    readonly property real baseWidth: (items.length + 2) * pitch - Tokens.dockSpacing + 1 + Tokens.dockSpacing
    color: "transparent"
    title: "shelf-dock"
    visible: false

    // Pinned items persist in ~/.config/shelf/shell.conf; app ids are XDG desktop ids, uninstalled ones are skipped.
    readonly property var pinned: ShellSettings.dockPins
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
        // screen coords of the icon's top centre: the Dock is centred and anchored to the bottom edge
        const pt = item.mapToItem(dock.contentItem, item.width / 2, 0)
        const sw = dock.screen ? dock.screen.width : 1440, sh = dock.screen ? dock.screen.height : 900
        ShellState.openContextMenu(items, (sw - dock.width) / 2 + pt.x,
                                   sh - Tokens.dockBottomMargin - dock.height + pt.y - 10, true)
    }
    Connections {
        target: ShellState
        function onDockMenuRequested(appId) {
            for (let i = 0; i < rep.count; ++i)
                if (rep.itemAt(i).app.appId === appId) { dock.openMenuFor(rep.itemAt(i)); return }
            console.warn("DockMenu: no item", appId)
        }
    }
    function syncBlur() {
        LayerShell.setBlurRect(dock, shelf.x, shelf.y, shelf.width, shelf.height)
        LayerShell.setInputRect(dock, shelf.x, shelf.y, shelf.width, shelf.height)
    }
    onWidthChanged: syncBlur()

    Item {
        id: shelf
        x: (dock.width - width) / 2
        y: dock.headroom
        onXChanged: dock.syncBlur()
        onWidthChanged: dock.syncBlur()
        width: row.width + Tokens.dockPadding * 2
        HoverHandler {
            onPointChanged: dock.hoverX = hovered ? point.position.x : -1
            onHoveredChanged: if (!hovered) dock.hoverX = -1
        }
        height: dock.iconSize + Tokens.dockPadding * 2

        Capsule {
            anchors.fill: parent
            radius: Tokens.dockRadius
            // Golden Gate dock is the clearest glass in the system: low tint, bright rim
            tint: Tokens.dark ? Qt.rgba(0.12, 0.12, 0.13, 0.12 + 0.3 * Tokens.glassOpacity)
                              : Qt.rgba(1, 1, 1, 0.10 + 0.3 * Tokens.glassOpacity)
            border.color: Qt.rgba(1, 1, 1, 0.42)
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
                    anchors.bottom: parent ? parent.bottom : undefined
                    running: dock.runningEntry(modelData.appId) || null
                    pinned: dock.pinned.indexOf(modelData.appId) >= 0
                    bubbleParent: dock.contentItem
                    onContextMenu: (item) => dock.openMenuFor(item)
                }
            }
            Rectangle {   // separator
                width: 1
                height: dock.iconSize * 0.82
                anchors.bottom: parent.bottom
                anchors.bottomMargin: dock.iconSize * 0.09
                color: Qt.rgba(1, 1, 1, 0.35)
            }
            DockItem { app: ({ appId: "downloads", name: "Downloads", icon: "downloads-stack" }); size: dock.sizeAt(rep.count)
                       anchors.bottom: parent.bottom; bubbleParent: dock.contentItem }
            DockItem { app: ({ appId: "trash", name: "Trash", icon: "trash-empty" }); size: dock.sizeAt(rep.count + 1)
                       anchors.bottom: parent.bottom; bubbleParent: dock.contentItem }
        }
    }
}
