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
    property var running: ["org.shelf.finder"]
    readonly property var items: {
        AppsModel.count  // re-evaluate on reload
        const out = []
        for (const id of pinned) {
            if (id === "apps") { out.push({ appId: "apps", name: "Apps", icon: "apps" }); continue }
            const a = AppsModel.get(id)
            if (a.appId) out.push(a)
        }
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

        Rectangle {
            anchors.fill: parent
            radius: Tokens.dockRadius
            // Golden Gate dock is the clearest glass in the system: low tint, bright rim
            color: Tokens.dark ? Qt.rgba(0.12, 0.12, 0.13, 0.12 + 0.3 * Tokens.glassOpacity)
                               : Qt.rgba(1, 1, 1, 0.10 + 0.3 * Tokens.glassOpacity)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.42)
        }
        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: parent.height * 0.5
            radius: Tokens.dockRadius - 1
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.16) }
                GradientStop { position: 1; color: "transparent" }
            }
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
                    isRunning: dock.running.indexOf(modelData.appId) >= 0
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
