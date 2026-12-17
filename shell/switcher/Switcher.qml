import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Cmd+Tab application switcher (IDEA.md 5.3): one row of app icons on glass, most recent first; the highlighted app
// is activated when Cmd is released. Q quits it, H hides it, Esc cancels. Tab / Shift+Tab / Left / Right move; Down
// or Up opens App Exposé for it.
// Golden Gate metrics (SPEC-cc-menus-switcher.md 3): 128 pt icons at a 134 pt pitch, width 43 + 134·n, height 174,
// radius 55, centred on screen; 120 pt r30 selection; the name 14 pt semibold under the selected icon.
// Scaled down as a whole when it wouldn't fit the screen.
Window {
    id: sw
    readonly property real naturalWidth: count * Tokens.switcherPitch + 2 * Tokens.switcherSidePadding
    readonly property real fit: Math.min(1, ((screen ? screen.width : 1440) - 2 * Tokens.switcherScreenMargin) / naturalWidth)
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
    width: Math.round(naturalWidth * fit)
    height: Math.round(Tokens.switcherHeight * fit)
    color: "transparent"
    title: "shelf-switcher"
    visible: false

    Component.onCompleted: {
        LayerShell.configure(sw, "shelf-switcher", [], -1, "overlay", "exclusive")
        // mapped (and focused, to watch Cmd) from the shortcut on; drawn only once revealed
        visible = Qt.binding(() => ShellState.switcherOpen || motion.shown)
    }
    // macOS: a quick Cmd+Tab flips to the previous app without flashing the switcher; the panel shows only once Cmd
    // has been held for motion.switcherShowDelayMs, then fades in quickly (no zoom) and is gone right after release.
    property bool revealed: false
    Timer { id: revealDelay; interval: Tokens.switcherShowDelay; onTriggered: sw.revealed = ShellState.switcherOpen }
    Connections {
        target: ShellState
        function onSwitcherOpenChanged() {
            const open = ShellState.switcherOpen
            if (!shellWindowed) {   // the surface passes clicks/keys while it fades out (PanelMotion passInput)
                LayerShell.setInputRect(sw, open ? 0 : -1, open ? 0 : -1, open ? 0 : 1, open ? 0 : 1)
                LayerShell.setKeyboard(sw, open ? "exclusive" : "none")
            }
            if (open) {
                motion.push()
                keys.forceActiveFocus()
                release.start()
                if (revealDelay.interval > 0) revealDelay.restart(); else sw.revealed = true
            } else {
                revealDelay.stop()
                sw.revealed = false
            }
        }
    }
    PanelMotion {
        id: motion
        window: sw
        target: content
        open: sw.revealed
        passInput: false
        inRole: "menuIn"
        outRole: "menuIn"
        scaleFrom: 1
    }

    Connections {
        target: ShellState
        function onSwitcherCommitted(i) {
            const a = sw.apps[((i % sw.count) + sw.count) % sw.count]
            if (a && a.wlId) WindowTracker.activateApp(a.wlId)
        }
    }
    // Commit on Cmd release. Key release events for a modifier pressed before the surface got focus aren't
    // guaranteed, so poll the modifier state too - but only once the switcher has the keyboard: on Wayland the
    // modifier state is what the compositor last sent this client, and before the switcher's surface is focused
    // that is "no modifiers" (the shortcut reached the shell through kglobalaccel, not as a key event). Polling
    // earlier committed within 30 ms, so the switcher never showed. If focus never arrives, give up after 1 s.
    Timer {
        id: release
        interval: 30; repeat: true
        property int waited: 0
        onRunningChanged: waited = 0
        onTriggered: {
            if (!ShellState.switcherOpen) { stop(); return }
            if (ShellState.demo) return
            if (!sw.active && (waited += interval) < 1000) return
            if (!ShellState.cmdHeld()) { stop(); ShellState.SwitcherCommit() }
        }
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
            // Down / Up: the selected app's windows (App Exposé), like macOS
            else if (e.key === Qt.Key_Down || e.key === Qt.Key_Up) { ShellState.SwitcherCommit(); ShellState.kwinShortcut("Shelf App Expose"); e.accepted = true }
        }
        Keys.onReleased: (e) => { if (e.key === Qt.Key_Meta || e.key === Qt.Key_Super_L || e.key === Qt.Key_Super_R) ShellState.SwitcherCommit() }
    }

    Item {
        id: content
        width: sw.naturalWidth; height: Tokens.switcherHeight
        scale: sw.fit
        transformOrigin: Item.TopLeft

        Rectangle {   // light clear glass: ~30% grey veil over the blur shelf-glass draws (scope shelf-switcher)
            anchors.fill: parent
            radius: Tokens.switcherRadius
            color: Tokens.reduceTransparency ? Tokens.switcherReducedFill : Tokens.switcherVeil
        }
        GlassRim {
            anchors.fill: parent
            radius: Tokens.switcherRadius
            lightX: 0; lightY: -1
            rimWidth: 1; glowWidth: 1; base: 0.3; strength: 0.7; glow: 0
            color: Tokens.switcherRim
        }
        Repeater {
            model: sw.apps
            Item {
                id: cell
                required property var modelData
                required property int index
                x: Tokens.switcherSidePadding + index * Tokens.switcherPitch
                y: 0
                width: Tokens.switcherPitch; height: Tokens.switcherHeight
                readonly property bool sel: index === sw.current
                Rectangle {
                    id: selection
                    x: (parent.width - width) / 2; y: Tokens.switcherTopPadding
                    width: Tokens.switcherSelectionSize; height: width
                    radius: Tokens.switcherSelectionRadius
                    color: Tokens.switcherSelection
                    visible: cell.sel
                }
                AppIcon {
                    x: (parent.width - width) / 2; y: Tokens.switcherTopPadding + (Tokens.switcherSelectionSize - height) / 2
                    name: cell.modelData.icon; size: Tokens.switcherIcon
                }
                MouseArea {
                    x: selection.x; y: selection.y; width: selection.width; height: selection.height
                    hoverEnabled: true
                    onEntered: ShellState.switcherIndex = cell.index
                    onClicked: { ShellState.switcherIndex = cell.index; ShellState.SwitcherCommit() }
                }
            }
        }
        FontMetrics { id: labelMetrics; font: Tokens.switcherLabelFont }
        TextMetrics { id: capMetrics; font: Tokens.switcherLabelFont; text: "H" }   // -tightBoundingRect.y = cap height
        Text {   // name of the selected app, centred under its selection; cap top labelGap below it
            x: Tokens.switcherSidePadding + sw.current * Tokens.switcherPitch + Tokens.switcherPitch / 2 - width / 2
            y: Tokens.switcherTopPadding + Tokens.switcherSelectionSize + Tokens.switcherLabelGap - (labelMetrics.ascent + capMetrics.tightBoundingRect.y)
            text: sw.apps[sw.current] ? sw.apps[sw.current].name : ""
            font: Tokens.switcherLabelFont
            color: Tokens.labelPrimary
        }
    }
}
