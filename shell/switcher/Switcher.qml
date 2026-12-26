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
            const a = AppsModel.windowApp(wl)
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

    // The surface maps as soon as Cmd+Tab is pressed (invisible, glass at opacity 0) so it gets the keyboard and sees
    // Cmd go up; the panel itself only shows once Cmd+Tab has been held for switcherShowDelay. A quick tap switches
    // to the previous app with no panel flashing, like macOS. It is there in one frame and fades out in place after the
    // release, over the app that has already come forward (SPEC-desktop-motion.md 10).
    property bool revealed: false
    HoverIntent { id: hoverIntent }
    Timer {
        id: revealDelay
        interval: Tokens.switcherShowDelay
        onTriggered: sw.revealed = ShellState.switcherOpen
    }
    readonly property bool isOpen: ShellState.switcherOpen
    onIsOpenChanged: {
        {
            const open = isOpen
            if (!shellWindowed) {
                LayerShell.setInputRect(sw, open ? 0 : -1, open ? 0 : -1, open ? 0 : 1, open ? 0 : 1)
                LayerShell.setKeyboard(sw, open ? "exclusive" : "none")
            }
            if (open) {
                hoverIntent.last = null
                motion.push()   // glass at the current (closed) opacity before the surface maps
                keys.forceActiveFocus()
                release.start()
                if (ShellState.demo || Tokens.switcherShowDelay <= 0) sw.revealed = true
                else revealDelay.restart()
            } else {
                revealDelay.stop()
                sw.revealed = false
            }
        }
    }
    Component.onCompleted: {
        LayerShell.configure(sw, "shelf-switcher", [], -1, "overlay", "none")
        visible = Qt.binding(() => ShellState.switcherOpen || motion.shown)
    }
    PanelMotion {
        id: motion
        window: sw
        target: content
        open: ShellState.switcherOpen && sw.revealed
        inRole: "switcherIn"
        outRole: "switcherOut"; outCurve: "easeInOut"
        scaleFrom: 1
        fromFirstFrame: true
        passInput: false   // input and keyboard follow switcherOpen (above), not the delayed reveal
    }

    Connections {
        target: ShellState
        function onSwitcherCommitted(i) {
            const a = sw.apps[((i % sw.count) + sw.count) % sw.count]
            if (a && a.wlId) WindowTracker.activateApp(a.wlId)
        }
    }
    // Down: that app's windows (App Exposé). KWin shows those of the active app, and activating one takes a round trip:
    // asked for in the same breath it could still show the windows of the app before.
    property string exposing: ""
    function showWindows() {
        const a = apps[current]
        ShellState.SwitcherCommit()
        if (!a || !a.wlId) return
        if (WindowTracker.activeAppId === a.wlId) { ShellState.kwinShortcut("Shelf App Expose"); return }
        exposing = a.wlId
        exposeLimit.restart()
    }
    Connections {
        target: WindowTracker
        function onActiveChanged() {
            if (sw.exposing === "" || WindowTracker.activeAppId !== sw.exposing) return
            sw.exposing = ""
            ShellState.kwinShortcut("Shelf App Expose")
        }
    }
    Timer { id: exposeLimit; interval: Tokens.switcherExposeWait; onTriggered: sw.exposing = "" }   // it never came forward: nothing to show

    // Commit on Cmd release. Key release events for a modifier pressed before the surface got focus aren't
    // guaranteed, so poll the modifier state too - but only once the switcher has the keyboard: on Wayland the
    // modifier state is what the compositor last sent this client, and before the switcher's surface is focused
    // that is "no modifiers" (the shortcut reached the shell through kglobalaccel, not as a key event). Polling
    // earlier committed within 30 ms, so the switcher never showed. If focus never arrives, give up after 1 s.
    // An arrow key isn't a release: keyd sends Cmd+Left/Right as Home/End and Cmd+Up/Down as Ctrl+Home/End, with Cmd
    // up for as long as the arrow is down. So Cmd has to stay up for three polls with no such key held.
    property bool arrowHeld: false
    Timer {
        id: release
        interval: 8; repeat: true
        property int waited: 0
        property int gone: 0
        onRunningChanged: { waited = 0; gone = 0; sw.arrowHeld = false }
        onTriggered: {
            if (!ShellState.switcherOpen) { stop(); return }
            if (ShellState.demo) return
            if (!sw.active && (waited += interval) < 1000) return   // no focus yet: modifiers unknown
            if (ShellState.cmdHeld() || sw.arrowHeld) gone = 0
            else if (++gone >= 3) { stop(); ShellState.SwitcherCommit() }
        }
    }

    // Cmd+Q / Cmd+H are global shortcuts (they work in every app), so while the switcher is open they arrive here
    // through ShellState rather than as key events
    Connections {
        target: ShellState
        function onSwitcherAppKey(key) {
            const a = sw.apps[sw.current]
            if (!a || !a.wlId) return
            if (key === "q") WindowTracker.closeApp(a.wlId)
            else if (key === "h") WindowTracker.hideApp(a.wlId)
        }
    }

    Item {
        id: keys
        focus: true
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Home || e.key === Qt.Key_End) {   // the arrows through keyd
                sw.arrowHeld = true
                const d = e.key === Qt.Key_Home ? -1 : 1
                if (e.modifiers & Qt.ControlModifier) sw.showWindows()
                else ShellState.switcherIndex = sw.current + d
                e.accepted = true
            } else if (e.key === Qt.Key_Tab || e.key === Qt.Key_Right) { ShellState.switcherIndex = sw.current + 1; e.accepted = true }
            else if (e.key === Qt.Key_Backtab || e.key === Qt.Key_Left) { ShellState.switcherIndex = sw.current - 1; e.accepted = true }
            else if (e.key === Qt.Key_Escape) { ShellState.SwitcherCancel(); e.accepted = true }
            else if (e.key === Qt.Key_Q) { const a = sw.apps[sw.current]; if (a.wlId) WindowTracker.closeApp(a.wlId); e.accepted = true }
            else if (e.key === Qt.Key_H) { const a = sw.apps[sw.current]; if (a.wlId) WindowTracker.hideApp(a.wlId); e.accepted = true }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { ShellState.SwitcherCommit(); e.accepted = true }
            // Down / Up: the selected app's windows (App Exposé), like macOS
            else if (e.key === Qt.Key_Down || e.key === Qt.Key_Up) { sw.showWindows(); e.accepted = true }
        }
        Keys.onReleased: (e) => { if (!e.isAutoRepeat && (e.key === Qt.Key_Home || e.key === Qt.Key_End)) sw.arrowHeld = false }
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
                    id: rowMouse
                    hoverEnabled: true
                    onEntered: if (hoverIntent.moved(rowMouse)) ShellState.switcherIndex = cell.index
                    onPositionChanged: if (hoverIntent.moved(rowMouse)) ShellState.switcherIndex = cell.index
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
