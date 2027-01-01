import QtQuick
import QtCore
import Qt.labs.folderlistmodel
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
    // App Exposé's app: the one in front when it opened. Following the active window meanwhile would swap the windows
    // in the middle of the animation.
    property string activeClass: ""
    function takeActive() { activeClass = KWin.Workspace.activeWindow ? KWin.Workspace.activeWindow.resourceClass : "" }

    // Shelf's wallpaper (shelf-shell publishes the current file here). The views draw it at three sizes per screen
    // (full screen, the Spaces band's tiny blur decode, the Space thumbnails); preloads below keep those decoded in
    // Qt's pixmap cache so an open never starts on an empty background (loading per open showed a dark grey
    // background for the first frames). The shell publishes the file as a symlink it replaces on every change (new
    // picture, light/dark frame): the folder model below sees that and bumps `rev`, so the new copy (`wallpaper`) is
    // decoded in the background long before the next open; until it is, views keep the copy decoded before
    // (`wallpaperReady`, WallpaperImage.qml). (Re-reading at open time showed the previous picture for ~150 ms.)
    readonly property string wallpaperBase: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper?rev="
    property int wallpaperRev: 0
    property int wallpaperReadyRev: 0
    readonly property url wallpaper: wallpaperBase + wallpaperRev
    readonly property url wallpaperReady: wallpaperBase + wallpaperReadyRev
    property FolderListModel wallpaperWatch: FolderListModel {
        folder: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf"
        nameFilters: ["lock-wallpaper"]
        showDirs: false
        showHidden: true
        onCountChanged: effect.wallpaperRev++
        onDataChanged: effect.wallpaperRev++
    }
    // A wallpaper per Space (Show on all Spaces off): the shell writes id -> picture beside it. {} = one for all.
    property int spacesRev: 0
    property FolderListModel spacesWatch: FolderListModel {
        folder: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf"
        nameFilters: ["spaces.ini"]
        showDirs: false
        onCountChanged: effect.spacesRev++
        onDataChanged: effect.spacesRev++
    }
    // and at each open: a folder that wasn't there when KWin started (the first login) is never watched
    property Connections spacesOnOpen: Connections { target: effect; function onVisibleChanged() { if (effect.visible) effect.spacesRev++ } }
    property Component spacesFile: Component { Settings { location: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/spaces.ini"; category: "Spaces" } }
    readonly property var spacePictures: {
        const o = {}, desks = KWin.Workspace.desktops
        if (spacesRev >= 0) {
            const file = spacesFile.createObject(effect)   // a new one: it reads what the file says now
            for (const d of desks) { const p = String(file.value(d.id, "")); if (p !== "") o[d.id] = p }
            file.destroy()
        }
        return o
    }
    function wallpaperFor(desk) { return desk && spacePictures[desk.id] || wallpaper }
    function wallpaperReadyFor(desk) { return desk && spacePictures[desk.id] || wallpaperReady }

    // Not while KWin starts: no program gets an answer from KWin until its effects are loaded, and the decodes would run beside
    // the shell's first frames
    property bool preload: false
    property Connections preloadOnOpen: Connections { target: effect; function onVisibleChanged() { effect.preload = true } }
    property Timer preloadTimer: Timer { interval: 3000; running: true; onTriggered: effect.preload = true }
    property Instantiator wallpaperPreloads: Instantiator {
        model: effect.preload ? KWin.Workspace.screens : []
        delegate: QtObject {
            required property QtObject modelData
            readonly property real w: modelData.geometry.width
            readonly property real h: modelData.geometry.height
            readonly property real cardW: Math.round(effect.motion.thumbHeight * w / h)
            property Image full: Image { source: effect.wallpaper; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                         sourceSize: Qt.size(w, h)
                                         onStatusChanged: if (status === Image.Ready && source === effect.wallpaper) effect.wallpaperReadyRev = effect.wallpaperRev }
            property Image fullReady: Image { source: effect.wallpaperReady; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                              sourceSize: Qt.size(w, h) }
            property Image band: Image { source: effect.wallpaper; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                         sourceSize: Qt.size(Math.round(w / effect.motion.bandDownscale), Math.round(h / effect.motion.bandDownscale)) }
            property Image thumb: Image { source: effect.wallpaper; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                          sourceSize: Qt.size(cardW * 2, effect.motion.thumbHeight * 2) }
            property Image bandReady: Image { source: effect.wallpaperReady; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                              sourceSize: Qt.size(Math.round(w / effect.motion.bandDownscale), Math.round(h / effect.motion.bandDownscale)) }
            property Image thumbReady: Image { source: effect.wallpaperReady; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                               sourceSize: Qt.size(cardW * 2, effect.motion.thumbHeight * 2) }
        }
    }

    property Instantiator spacePreloads: Instantiator {
        model: effect.preload ? KWin.Workspace.screens : []
        delegate: Instantiator {
            id: ofScreen
            required property QtObject modelData
            readonly property real w: modelData.geometry.width
            readonly property real h: modelData.geometry.height
            model: [...new Set(Object.values(effect.spacePictures))]
            delegate: QtObject {
                required property string modelData
                property Image full: Image { source: modelData; fillMode: Image.PreserveAspectCrop; asynchronous: true; sourceSize: Qt.size(ofScreen.w, ofScreen.h) }
                property Image band: Image { source: modelData; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                             sourceSize: Qt.size(Math.round(ofScreen.w / effect.motion.bandDownscale), Math.round(ofScreen.h / effect.motion.bandDownscale)) }
                property Image thumb: Image { source: modelData; fillMode: Image.PreserveAspectCrop; asynchronous: true
                                              sourceSize: Qt.size(Math.round(effect.motion.thumbHeight * ofScreen.w / ofScreen.h) * 2, effect.motion.thumbHeight * 2) }
            }
        }
    }

    function open(m) {
        const fresh = !visible
        if (fresh || mode !== m) takeActive()
        mode = m
        closing = false
        visible = true
        // Building the views and drawing them the first time takes 45-60 ms on the 200 Hz screen; started right away,
        // the spring had already run through its first fifth when the first frame showed. Start once they're drawn.
        if (fresh && progress === 0) { firstFrames.n = 0; firstFrames.restart() }
        else settle(1)
    }
    FrameAnimation {
        id: firstFrames
        property int n: 0
        onTriggered: if (++n >= 2) { stop(); effect.settle(1) }
    }
    function close(w) {
        if (!visible) return
        firstFrames.stop()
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
        anim.duration = Math.max(motion.minSettleMs, (to > 0 ? motion.openSettleMs : motion.closeSettleMs) * Math.abs(to - progress))
        // From rest (0 or 1) the spring starts at zero velocity like a CASpringAnimation; mid-way (a released
        // gesture, a reversed toggle) the motion is already moving, so continue it decelerating instead of stalling.
        anim.easing.bezierCurve = (progress === 0 || progress === 1) ? motion.curveSpring : motion.curveEaseOut
        anim.start()
    }
    // Ctrl+Left/Right: the Space next to the current one on the display in use (Displays have separate Spaces)
    function switchSpace(step) {
        const out = KWin.Workspace.activeScreen
        const ds = KWin.Workspace.desktops
        const i = ds.indexOf(KWin.Workspace.currentDesktopForScreen(out)) + step
        if (i >= 0 && i < ds.length) KWin.Workspace.setCurrentDesktopForScreen(ds[i], out)
    }

    // ---- full-screen Spaces (IDEA.md 5.8): a window that goes full screen gets a Space of its own right after the
    // one it was on, named after the app; leaving full screen (or closing the window) puts it back and removes the
    // Space. fsSpaces: window internalId -> { window, space, origin }.
    property var fsSpaces: ({})
    property int fsRev: 0   // bumps when fsSpaces changes (bindings on isFullScreenSpace)
    function appName(w) {
        const id = String(w.desktopFileName || w.resourceClass || w.caption)
        const last = id.split(".").pop()
        return last ? last.charAt(0).toUpperCase() + last.slice(1) : w.caption
    }
    function isFullScreenSpace(desk) {
        fsRev
        for (const k in fsSpaces) if (fsSpaces[k].space === desk) return true
        return false
    }
    function enterFullScreenSpace(w) {
        const id = String(w.internalId)
        if (fsSpaces[id] || !w.normalWindow || w.skipSwitcher) return
        const origin = w.desktops.length === 1 ? w.desktops[0] : KWin.Workspace.currentDesktopForScreen(w.output)
        const at = KWin.Workspace.desktops.indexOf(origin) + 1
        KWin.Workspace.createDesktop(at, appName(w))
        const space = KWin.Workspace.desktops[at]
        if (!space) return
        const m = fsSpaces; m[id] = { window: w, space: space, origin: origin }; fsSpaces = m; fsRev++
        // It grows in place while the desktop goes by behind it (SPEC-desktop-motion.md 16). A window that belongs to the new
        // Space comes sliding in with it, so until the motion is over it is on every Space.
        w.desktops = []
        KWin.Workspace.setCurrentDesktopForScreen(space, w.output)
        KWin.Workspace.activeWindow = w
        fsSettle.restart()
    }
    property Timer fsSettle: Timer {
        interval: effect.motion.fullScreenInMs
        onTriggered: {
            for (const k in effect.fsSpaces) {
                const e = effect.fsSpaces[k]
                if (e.window && e.window.desktops.length !== 1) e.window.desktops = [e.space]
            }
        }
    }
    function leaveFullScreenSpace(id, closed) {
        const e = fsSpaces[id]
        if (!e) return
        const m = fsSpaces; delete m[id]; fsSpaces = m; fsRev++
        const ds = KWin.Workspace.desktops
        const back = ds.indexOf(e.origin) >= 0 ? e.origin : ds[Math.max(0, ds.indexOf(e.space) - 1)]
        if (!closed && e.window) e.window.desktops = [back]
        if (e.window && e.window.output) KWin.Workspace.setCurrentDesktopForScreen(back, e.window.output)
        else KWin.Workspace.currentDesktop = back
        if (ds.indexOf(e.space) >= 0 && ds.length > 1) KWin.Workspace.removeDesktop(e.space)
    }
    // Spaces bar remove badge: a full-screen Space leaves full screen, any other Space is removed (KWin moves its
    // windows to a neighbour)
    function removeSpace(desk) {
        for (const k in fsSpaces) if (fsSpaces[k].space === desk) { fsSpaces[k].window.fullScreen = false; return }
        if (KWin.Workspace.desktops.length > 1) KWin.Workspace.removeDesktop(desk)
    }
    property Instantiator fullScreenWatch: Instantiator {
        model: KWin.WindowModel {}
        delegate: QtObject {
            id: watch
            required property QtObject window
            readonly property string wid: String(window.internalId)
            property Connections conn: Connections {
                target: watch.window
                function onFullScreenChanged() {
                    if (watch.window.fullScreen) effect.enterFullScreenSpace(watch.window)
                    else effect.leaveFullScreenSpace(watch.wid, false)
                }
            }
            Component.onCompleted: if (window.fullScreen) effect.enterFullScreenSpace(window)
            Component.onDestruction: effect.leaveFullScreenSpace(wid, true)
        }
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
    KWin.ShortcutHandler {   // macOS Ctrl+Cmd+F (View > Enter Full Screen); the green button does the same
        name: "Shelf Toggle Full Screen"
        text: "Enter / exit full screen (own Space)"
        sequence: "Meta+Ctrl+F"
        onActivated: { const w = KWin.Workspace.activeWindow; if (w && w.normalWindow && w.fullScreenable) w.fullScreen = !w.fullScreen }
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
            if (!open) { takeActive(); mode = dir === "up" ? "all" : "app"; closing = false; visible = true; target = null }
            anim.stop()
            firstFrames.stop()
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
