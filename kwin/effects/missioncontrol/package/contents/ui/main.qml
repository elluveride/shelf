import QtQuick
import org.kde.kwin as KWin
import org.kde.kwin.private.effects

// Shelf Mission Control (IDEA.md 5.8), a declarative KWin effect. One value, `progress` (0 = desktop, 1 = spread),
// drives every window through ExpoCell.partialActivationFactor, so keyboard toggles animate it and three-finger
// swipes track it 1:1. App Exposé is the same view filtered to the active app. Ctrl+Left/Right switch Spaces.
KWin.SceneEffect {
    id: effect

    property real progress: 0
    property string mode: "all"         // "all" | "app"
    property bool closing: false
    property bool tracking: false        // a gesture is driving progress
    property var target: null            // window to activate once the close animation ends
    property bool showSpaces: false      // Spaces bar expanded to thumbnails without hovering it
    readonly property MCTokens motion: MCTokens {}   // spring curve + settle time (design/tokens.json motion.*)
    readonly property string activeClass: KWin.Workspace.activeWindow ? KWin.Workspace.activeWindow.resourceClass : ""

    function open(m) {
        mode = m
        closing = false
        visible = true
        settle(1)
    }
    function close(w) {
        if (!visible) return
        target = w || null
        if (target) KWin.Workspace.activeWindow = target   // activate now so it animates to the top of the stack
        closing = true
        settle(0)
    }
    function toggle(m) {
        if (visible && !closing && mode === m) close()
        else open(m)
    }
    function settle(to) {
        anim.stop()
        anim.from = progress
        anim.to = to
        // springs (IDEA.md 6): critically damped spring settle time for full travel, shorter for partial travel
        anim.duration = Math.max(motion.minSettleMs, motion.springSettleMs * Math.abs(to - progress))
        // From rest (0 or 1) the spring starts at zero velocity like a CASpringAnimation; mid-way (a released
        // gesture, a reversed toggle) the motion is already moving, so continue it decelerating instead of stalling.
        anim.easing.bezierCurve = (progress === 0 || progress === 1) ? motion.curveSpring : motion.curveEaseOut
        anim.start()
    }
    function switchSpace(step) {
        const ds = KWin.Workspace.desktops
        const i = ds.indexOf(KWin.Workspace.currentDesktop) + step
        if (i >= 0 && i < ds.length) KWin.Workspace.currentDesktop = ds[i]
    }

    NumberAnimation {
        id: anim
        target: effect
        property: "progress"
        easing.type: Easing.BezierSpline
        onFinished: if (effect.closing) { effect.visible = false; effect.closing = false; effect.target = null; effect.showSpaces = false }
    }

    delegate: MissionControlView { mc: effect }

    KWin.ShortcutHandler {
        name: "Shelf Mission Control"
        text: "Mission Control"
        sequence: "Ctrl+Up"
        onActivated: effect.toggle("all")
    }
    KWin.ShortcutHandler {
        name: "Shelf Mission Control (F3)"
        text: "Mission Control (F3 / Mission Control key)"
        sequence: "F3"
        onActivated: effect.toggle("all")
    }
    KWin.ShortcutHandler {   // unbound by default: keyboard path to the Space thumbnails
        name: "Shelf Mission Control Spaces"
        text: "Mission Control with Space thumbnails"
        sequence: ""
        onActivated: { effect.showSpaces = true; if (!effect.visible || effect.closing) effect.open("all") }
    }
    KWin.ShortcutHandler {
        name: "Shelf App Expose"
        text: "App Exposé"
        sequence: "Ctrl+Down"
        onActivated: effect.toggle("app")
    }
    KWin.ShortcutHandler {
        name: "Shelf Space Left"
        text: "Move left a Space"
        sequence: "Ctrl+Left"
        onActivated: effect.switchSpace(-1)
    }
    KWin.ShortcutHandler {
        name: "Shelf Space Right"
        text: "Move right a Space"
        sequence: "Ctrl+Right"
        onActivated: effect.switchSpace(1)
    }

    // three-finger swipes, tracked 1:1 (5.11)
    KWin.SwipeGestureHandler {
        direction: KWin.SwipeGestureHandler.Direction.Up
        fingerCount: 3
        onProgressChanged: {
            if (!effect.visible) { effect.mode = "all"; effect.closing = false; effect.visible = true }
            effect.tracking = true
            anim.stop()
            effect.progress = Math.min(1, progress)
        }
        onActivated: { effect.tracking = false; effect.open("all") }
        onCancelled: { effect.tracking = false; effect.close() }
    }
    KWin.SwipeGestureHandler {
        direction: KWin.SwipeGestureHandler.Direction.Down
        fingerCount: 3
        onProgressChanged: {
            effect.tracking = true
            anim.stop()
            if (effect.visible && effect.mode === "all") {
                effect.progress = Math.max(0, 1 - progress)          // swipe down closes Mission Control
            } else {
                if (!effect.visible) { effect.mode = "app"; effect.closing = false; effect.visible = true }
                effect.progress = Math.min(1, progress)
            }
        }
        onActivated: {
            effect.tracking = false
            if (effect.mode === "all" && effect.progress < 1) effect.close(); else effect.open("app")
        }
        onCancelled: { effect.tracking = false; effect.settle(effect.mode === "all" ? 1 : 0); if (effect.mode !== "all") effect.close() }
    }
}
