import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Cmd+Tab application switcher (IDEA.md 5.3): one row of app icons on glass, most recent first; the highlighted app
// is activated when Cmd is released. Q quits it, H hides it, Esc cancels. Tab / Shift+Tab / arrows move.
Window {
    id: sw
    readonly property real tile: Tokens.switcherIcon + 2 * Tokens.switcherTilePadding
    readonly property var apps: {
        AppsModel.count
        // Finder is always present, like macOS
        const out = []
        for (const wl of WindowTracker.appsByRecency) {
            const a = AppsModel.forAppId(wl)
            out.push({ wlId: wl, name: a.name || wl, icon: a.icon || wl })
        }
        if (!out.some((a) => a.name === "Finder")) out.push({ wlId: "", name: "Finder", icon: "finder" })
        return out
    }
    readonly property int count: apps.length
    readonly property int current: ((ShellState.switcherIndex % count) + count) % count
    width: Math.min(screen ? screen.width - 80 : 1200, count * tile + 2 * Tokens.switcherPadding)
    height: tile + 2 * Tokens.switcherPadding + 22
    color: "transparent"
    title: "shelf-switcher"
    visible: false

    Component.onCompleted: {
        LayerShell.configure(sw, "shelf-switcher", [], -1, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.switcherOpen)
    }
    onVisibleChanged: if (visible) { keys.forceActiveFocus(); release.start() }

    Connections {
        target: ShellState
        function onSwitcherCommitted(i) {
            const a = sw.apps[((i % sw.count) + sw.count) % sw.count]
            if (a && a.wlId) WindowTracker.activateApp(a.wlId)
        }
    }
    // Commit on Cmd release. Key release events for a modifier pressed before the surface got focus aren't
    // guaranteed, so poll the modifier state too.
    Timer {
        id: release
        interval: 30; repeat: true
        onTriggered: if (!sw.visible) stop(); else if (!ShellState.cmdHeld() && !ShellState.demo) { stop(); ShellState.SwitcherCommit() }
    }

    Item {
        id: keys
        focus: true
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Tab || e.key === Qt.Key_Right) { ShellState.switcherIndex = sw.current + 1; e.accepted = true }
            else if (e.key === Qt.Key_Backtab || e.key === Qt.Key_Left) { ShellState.switcherIndex = sw.current - 1; e.accepted = true }
            else if (e.key === Qt.Key_Escape) { ShellState.SwitcherCancel(); e.accepted = true }
            else if (e.key === Qt.Key_Q) { const a = sw.apps[sw.current]; if (a.wlId) WindowTracker.closeApp(a.wlId); e.accepted = true }
            else if (e.key === Qt.Key_H) { const a = sw.apps[sw.current]; if (a.wlId) WindowTracker.hideApp(a.wlId); e.accepted = true }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { ShellState.SwitcherCommit(); e.accepted = true }
        }
        Keys.onReleased: (e) => { if (e.key === Qt.Key_Meta || e.key === Qt.Key_Super_L || e.key === Qt.Key_Super_R) ShellState.SwitcherCommit() }
    }

    Capsule { anchors.fill: parent; radius: Tokens.switcherRadius }
    Row {
        id: row
        x: Tokens.switcherPadding; y: Tokens.switcherPadding
        Repeater {
            model: sw.apps
            Item {
                id: cell
                required property var modelData
                required property int index
                width: sw.tile; height: sw.tile
                readonly property bool sel: index === sw.current
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.switcherTileRadius
                    color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10)
                    visible: cell.sel
                }
                AppIcon { anchors.centerIn: parent; name: cell.modelData.icon; size: Tokens.switcherIcon }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: ShellState.switcherIndex = cell.index
                    onClicked: { ShellState.switcherIndex = cell.index; ShellState.SwitcherCommit() }
                }
            }
        }
    }
    Text {   // name of the selected app under the row
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 10 }
        x: Tokens.switcherPadding + sw.current * sw.tile + sw.tile / 2 - width / 2
        text: sw.apps[sw.current] ? sw.apps[sw.current].name : ""
        font: Tokens.bodyStyleEmphasizedFont
        color: Tokens.labelPrimary
    }
}
