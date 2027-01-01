import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Banner stack, top-right 8 pt under the menu bar (IDEA.md 5.6). One tiled "shelf-banner" glass surface sized to
// the stack, so clicks outside it reach the desktop.
Window {
    id: win
    width: Tokens.bannerWidth + 10 + Tokens.bannerRightGap   // to the screen edge: a banner slides off the screen, not off its surface
    height: Math.max(1, heldHeight + 12)
    // Grows at once but keeps its size until the last banner is gone: the banners below still have to slide up inside
    // it, and a resize under visible banners squashed them for a frame. Input is cut to the stack instead.
    property real heldHeight: 0
    function holdHeight() {
        heldHeight = col.height > 0 || leaving > 0 ? Math.max(heldHeight, col.height) : 0
        if (visible) LayerShell.setInputRect(win, 0, 0, width, col.height + 12)
    }
    color: "transparent"
    title: "shelf-banner"
    visible: false
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft   // the system's language is written right to left
    LayoutMirroring.enabled: mirrored
    LayoutMirroring.childrenInherit: true
    readonly property int way: mirrored ? -1 : 1
    function off(c) { return mirrored ? c.x + col.x + c.width : width - c.x }   // as far as it has to slide

    Component.onCompleted: {
        LayerShell.configure(win, "shelf-banner", ["top", mirrored ? "left" : "right"], -1, "overlay", "none",
                             { top: Tokens.menuBarHeight + Tokens.bannerTopGap - 6, right: 0, left: 0 })
        visible = Qt.binding(() => (NotificationsModel.bannerCount > 0 || win.leaving > 0) && !ShellState.notificationCenterOpen)
    }
    property int leaving: 0   // banners still sliding out
    // a banner's reply field has the keyboard while it is open; the front window gets it back afterwards
    property int replying: 0
    onReplyingChanged: {
        LayerShell.setKeyboard(win, replying > 0 ? "exclusive" : "none")
        if (replying === 0) refocus.restart()
    }
    Timer { id: refocus; interval: 50; onTriggered: WindowTracker.refocusActive() }
    onLeavingChanged: if (leaving === 0) holdHeight()
    function syncBlur() {
        const rects = []
        for (let i = 0; i < col.children.length; ++i) {
            const c = col.children[i]
            if (c.isTile && c.visible && c.height > 0) rects.push(Qt.rect(col.x + c.x + (c.slide || 0), col.y + c.y, c.width, c.height))
        }
        for (const g of ghosts.children)
            if (g.slide !== undefined) rects.push(Qt.rect(ghosts.x + g.x + g.slide, ghosts.y + g.y, g.width, g.height))
        LayerShell.setBlurRects(win, rects)
    }
    // A closed banner (its close button, a click, the app withdrawing it) leaves the model at once, and its delegate
    // with it: a stand-in slides out in its place, like a banner that times out.
    Connections {
        target: NotificationsModel
        function onRowsAboutToBeRemoved(parent, first, last) {
            if (!win.visible || Tokens.reduceMotion) return
            for (let i = first; i <= last; ++i) {
                const b = banners.itemAt(i)
                if (!b || !b.banner || b.p <= 0) continue
                ghost.createObject(ghosts, { notificationId: b.notificationId, index: b.index, appName: b.appName, appIcon: b.appIcon,
                    summary: b.summary, body: b.body, actions: b.actions, image: b.image, time: b.time, banner: true, preview: b.preview, replyPlaceholder: b.replyPlaceholder, phone: b.phone,
                    x: b.x, y: b.y, p: b.p })
            }
        }
    }
    property int closing: 0   // stand-ins still sliding out
    Item { id: ghosts; x: col.x; y: col.y }
    Component {
        id: ghost
        NotificationCard {
            id: g
            enabled: false
            property real p: 1
            readonly property real slide: win.way * (1 - p) * win.off(g)
            transform: Translate { x: g.slide }
            onSlideChanged: Qt.callLater(win.syncBlur)
            Component.onCompleted: { win.leaving += 1; win.closing += 1; gone.restart() }
            Component.onDestruction: { win.leaving -= 1; win.closing -= 1; Qt.callLater(win.syncBlur) }
            MotionAnimation { id: gone; target: g; property: "p"; to: 0; role: "appear"; curve: "easeIn"; onFinished: g.destroy() }
        }
    }
    onVisibleChanged: { drawn = false; if (visible) { holdHeight(); Qt.callLater(syncBlur) } }
    property bool drawn: false   // a banner that brings the surface with it starts to slide with its first picture
    Connections { target: win; enabled: !win.drawn; function onFrameSwapped() { win.drawn = win.visible } }

    Column {
        id: col
        x: win.mirrored ? Tokens.bannerRightGap : 10; y: 6
        spacing: 8
        onHeightChanged: { win.holdHeight(); Qt.callLater(win.syncBlur) }
        // a banner that comes or goes: the others slide to their new places with the spring
        // once a closed one has mostly slid out of the way: both are glass, text would show through text
        move: Transition {
            SequentialAnimation {
                PauseAnimation { duration: win.closing > 0 ? 0.6 * Tokens.motionDuration("appear") : 0 }
                MotionAnimation { properties: "y"; role: "panel" }
            }
        }
        Repeater {
            id: banners
            model: NotificationsModel
            // macOS: a banner slides in from the right screen edge with the spring and slides back out when it
            // expires or is dismissed into Notification Center (Reduce motion: fades). The surface's right edge is
            // the screen edge, so the slide reads as coming from off screen.
            NotificationCard {
                id: b
                isBanner: true
                visible: banner || out.running
                property real p: 0      // 0 off screen .. 1 in place
                readonly property real slide: (Tokens.reduceMotion ? 0 : win.way * (1 - p) * win.off(b)) + win.way * swiped
                opacity: Tokens.reduceMotion ? p : 1
                transform: Translate { x: b.slide }
                onSlideChanged: Qt.callLater(win.syncBlur)
                onYChanged: Qt.callLater(win.syncBlur)
                onBannerChanged: {
                    if (banner) { out.stop(); back.stop(); swiped = 0; gone = false; come() }
                    else { arrive.stop(); soft = 0; if (!gone) out.restart() }   // swiped away: it is off screen already
                }

                // Swipe to the screen's edge (macOS): dragged with the mouse, or two fingers on a touchpad. The banner follows
                // 1:1 and leaves when it was flicked or let go far enough out, else it springs back. It goes to
                // Notification Center, like a banner that timed out.
                property real swiped: 0
                property bool gone: false
                property var samples: []   // [ms, x] of the last moments, for the flick
                held: swipe.active || wheelEnd.running || swipeOut.running
                function follow(x) {
                    back.stop()
                    swiped = x >= 0 ? x : Math.max(-col.x + 2, x * Tokens.notificationCenterSwipeResist)
                    const now = Date.now()
                    samples = samples.filter((s) => now - s[0] < 80).concat([[now, x]])
                }
                function letGo() {
                    // speed of the last moments of movement, 0 when it rested before letting go; a burst of events
                    // delivered together is not a flick
                    const s = samples, last = s.length ? s[s.length - 1] : [0, 0]
                    const speed = s.length > 1 && Date.now() - last[0] < 120
                        ? (last[1] - s[0][1]) * 1000 / Math.max(16, last[0] - s[0][0]) : 0   // px/s
                    samples = []
                    if (swiped > 0 && speed > -Tokens.notificationCenterSwipeVelocity
                        && (speed > Tokens.notificationCenterSwipeVelocity || swiped > Tokens.notificationCenterSwipeDismiss * width)) swipeOut.restart()
                    else back.restart()
                }
                MotionAnimation { id: back; target: b; property: "swiped"; to: 0; role: "panel" }
                MotionAnimation {
                    id: swipeOut; target: b; property: "swiped"; to: win.off(b); role: "dismiss"; curve: "easeOut"
                    onFinished: { b.gone = true; NotificationsModel.hideBanner(b.notificationId) }
                }
                DragHandler {
                    id: swipe
                    target: null
                    enabled: !b.replying && !swipeOut.running
                    yAxis.enabled: false
                    dragThreshold: Tokens.notificationCenterSwipeStart
                    onActiveChanged: if (!active) b.letGo()
                    onActiveTranslationChanged: if (active) b.follow(win.way * activeTranslation.x)
                }
                WheelHandler {   // continuous scrolling only: a mouse wheel has no pixelDelta
                    target: null
                    orientation: Qt.Horizontal
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    enabled: swipe.enabled
                    property real sum: 0
                    onWheel: (e) => {
                        if (e.pixelDelta.x === 0) return
                        if (!wheelEnd.running) sum = 0
                        // the way the fingers went, whatever "Natural scrolling" says
                        sum += e.inverted ? e.pixelDelta.x : -e.pixelDelta.x
                        b.follow(win.way * sum)
                        wheelEnd.restart()
                    }
                }
                // the fingers lifted (Wayland's end-of-scroll event carries no distance and doesn't get here)
                Timer { id: wheelEnd; interval: 90; onTriggered: b.letGo() }
                Component.onCompleted: if (banner) come()
                function come() {
                    arrive.restart()
                    if (!win.drawn && !Tokens.reduceMotion) { arrive.pause(); arriveStart.wait() }
                }
                FirstFrame { id: arriveStart; window: win; onReady: if (arrive.paused) arrive.resume() }
                ParallelAnimation {
                    id: arrive
                    MotionAnimation { target: b; property: "p"; to: 1; role: "bannerSlide"; curve: "bannerSlide" }
                    MotionAnimation { target: b; property: "soft"; from: Tokens.reduceMotion ? 0 : 1; to: 0; role: "bannerSharpen"; curve: "easeOut" }
                }
                MotionAnimation {
                    id: out; target: b; property: "p"; to: 0; role: "appear"; curve: "easeIn"
                    onRunningChanged: if (running !== b.counted) { b.counted = running; win.leaving += running ? 1 : -1 }
                }
                property bool counted: false
                property bool repliesHere: false
                onReplyingChanged: if (replying !== repliesHere) { repliesHere = replying; win.replying += replying ? 1 : -1 }
                Component.onDestruction: { if (counted) win.leaving -= 1; if (repliesHere) win.replying -= 1 }
            }
        }
    }
}
