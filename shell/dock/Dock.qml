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
    readonly property real headroom: 58
    width: shelf.width
    height: shelf.height + headroom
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
    function syncBlur() { LayerShell.setBlurRect(dock, shelf.x, shelf.y, shelf.width, shelf.height) }
    onWidthChanged: syncBlur()

    Item {
        id: shelf
        y: dock.headroom
        width: row.width + Tokens.dockPadding * 2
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
            anchors.verticalCenter: parent.verticalCenter
            spacing: Tokens.dockSpacing
            Repeater {
                id: rep
                model: dock.items
                DockItem {
                    required property var modelData
                    app: modelData
                    size: dock.iconSize
                    running: dock.runningEntry(modelData.appId) || null
                    pinned: dock.pinned.indexOf(modelData.appId) >= 0
                    bubbleParent: dock.contentItem
                    onContextMenu: (item) => dock.openMenuFor(item)
                }
            }
            Rectangle {   // separator
                width: 1
                height: dock.iconSize * 0.82
                anchors.verticalCenter: parent.verticalCenter
                color: Qt.rgba(1, 1, 1, 0.35)
            }
            DockItem { app: ({ appId: "downloads", name: "Downloads", icon: "downloads-stack" }); size: dock.iconSize; bubbleParent: dock.contentItem }
            DockItem { app: ({ appId: "trash", name: "Trash", icon: "trash-empty" }); size: dock.iconSize; bubbleParent: dock.contentItem }
        }
    }
}
