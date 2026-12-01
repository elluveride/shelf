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

    // Pinned items; app ids are XDG desktop ids. Third-party ones appear only if installed.
    property var pinned: ["org.shelf.finder", "apps", "org.mozilla.firefox", "org.shelf.terminal", "org.kde.dolphin",
                          "org.shelf.textedit", "org.shelf.preview", "org.shelf.calculator", "org.shelf.activitymonitor",
                          "org.shelf.appstore", "org.shelf.settings"]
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
                model: dock.items
                DockItem {
                    required property var modelData
                    app: modelData
                    size: dock.iconSize
                    running: dock.runningEntry(modelData.appId) || null
                    bubbleParent: dock.contentItem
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
