import QtQuick
import QtCore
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

    // Shelf's wallpaper (shelf-shell publishes the current file here). The views draw it at three sizes per screen
    // (full screen, the Spaces band's tiny blur decode, the Space thumbnails); preloads below keep those decoded in
    // Qt's pixmap cache so an open never starts on an empty background. `rev` re-reads the file after every close
    // (the shell may have changed the wallpaper since): the next open hits the fresh copy.
    property int wallpaperRev: 0
    readonly property url wallpaper: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper?rev=" + wallpaperRev
    property Instantiator wallpaperPreloads: Instantiator {
        model: KWin.Workspace.screens
        delegate: QtObject {
            required property QtObject modelData
            readonly property real w: modelData.geometry.width
            readonly property real h: modelData.geometry.height
            readonly property real cardW: Math.round(effect.motion.thumbHeight * w / h)
            property Image full: Image { source: effect.wallpaper; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                         sourceSize: Qt.size(w, h) }
            property Image band: Image { source: effect.wallpaper; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                         sourceSize: Qt.size(Math.round(w / effect.motion.bandDownscale), Math.round(h / effect.motion.bandDownscale)) }
            property Image thumb: Image { source: effect.wallpaper; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                          sourceSize: Qt.size(cardW * 2, effect.motion.thumbHeight * 2) }
        }
    }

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
        onFinished: if (effect.closing) { effect.visible = false; effect.closing = false; effect.target = null; effect.showSpaces = false; effect.wallpaperRev++ }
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

    // ---- three-finger swipes (IDEA.md 5.11): progress follows the fingers 1:1 (every update moves `progress` by the
    // same amount the gesture moved, from wherever it was, so a swipe can catch a running animation without a jump);
    // the spring runs only after release. KWin reports a release short of its full distance as "cancelled", so the
    // outcome is decided here like macOS: a flick in either direction wins, otherwise past halfway completes.
    property string gestureRole: ""      // "open" | "close" | "" (gesture ignored)
    property real gestureStart: 0
    property var gestureSamples: []      // [ms, progress] of the last ~80 ms, for the release velocity
    readonly property real flickVelocity: 1.6   // progress/s that counts as a flick (≈ a full open in 0.6 s)
    function gestureUpdate(dir, p) {
        if (!tracking) {
            const open = visible && !closing
            if (!open) gestureRole = "open"
            else if ((mode === "all" && dir === "down") || (mode === "app" && dir === "up")) gestureRole = "close"
            else gestureRole = ""
            if (!gestureRole) return
            if (!open) { mode = dir === "up" ? "all" : "app"; closing = false; visible = true; target = null }
            anim.stop()
            tracking = true
            gestureStart = progress
            gestureSamples = []
        }
        if (!gestureRole) return
        const v = gestureRole === "open" ? gestureStart + p : gestureStart - p
        progress = Math.max(0, Math.min(1, v))
        const now = Date.now()
        gestureSamples = gestureSamples.filter((s) => now - s[0] <= 80).concat([[now, progress]])
    }
    function gestureEnd() {
        if (!tracking) return
        tracking = false
        // progress per second over the last 80 ms; fingers that rested before lifting carry no velocity
        const now = Date.now()
        const s = gestureSamples.filter((x) => now - x[0] <= 80)
        let vel = 0
        if (s.length > 1 && s[s.length - 1][0] > s[0][0])
            vel = (s[s.length - 1][1] - s[0][1]) * 1000 / (s[s.length - 1][0] - s[0][0])
        const stay = vel > flickVelocity ? true : vel < -flickVelocity ? false : progress >= 0.5
        if (stay) { closing = false; settle(1) } else close()
    }

    KWin.SwipeGestureHandler {
        id: swipeUp
        property bool active: false      // KWin starts and at once cancels the handler whose direction lost
        direction: KWin.SwipeGestureHandler.Direction.Up
        fingerCount: 3
        onProgressChanged: { active = true; effect.gestureUpdate("up", progress) }
        onActivated: if (active) { active = false; effect.gestureEnd() }
        onCancelled: if (active) { active = false; effect.gestureEnd() }
    }
    KWin.SwipeGestureHandler {
        id: swipeDown
        property bool active: false
        direction: KWin.SwipeGestureHandler.Direction.Down
        fingerCount: 3
        onProgressChanged: { active = true; effect.gestureUpdate("down", progress) }
        onActivated: if (active) { active = false; effect.gestureEnd() }
        onCancelled: if (active) { active = false; effect.gestureEnd() }
    }
}
