import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Banner stack, top-right 8 pt under the menu bar (IDEA.md 5.6). One tiled "shelf-banner" glass surface sized to
// the stack, so clicks outside it reach the desktop.
Window {
    id: win
    width: Tokens.bannerWidth + 16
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

    Component.onCompleted: {
        LayerShell.configure(win, "shelf-banner", ["top", "right"], -1, "overlay", "none",
                             { top: Tokens.menuBarHeight + Tokens.bannerTopGap - 6, right: 6 })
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
                    summary: b.summary, body: b.body, actions: b.actions, image: b.image, time: b.time, banner: true, preview: b.preview,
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
            readonly property real slide: (1 - p) * (win.width - x)
            transform: Translate { x: g.slide }
            onSlideChanged: Qt.callLater(win.syncBlur)
            Component.onCompleted: { win.leaving += 1; win.closing += 1; gone.restart() }
            Component.onDestruction: { win.leaving -= 1; win.closing -= 1; Qt.callLater(win.syncBlur) }
            MotionAnimation { id: gone; target: g; property: "p"; to: 0; role: "appear"; curve: "easeIn"; onFinished: g.destroy() }
        }
    }
    onVisibleChanged: if (visible) { holdHeight(); Qt.callLater(syncBlur) }

    Column {
        id: col
        x: 10; y: 6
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
                readonly property real slide: Tokens.reduceMotion ? 0 : (1 - p) * (win.width - x)
                opacity: Tokens.reduceMotion ? p : 1
                transform: Translate { x: b.slide }
                onSlideChanged: Qt.callLater(win.syncBlur)
                onYChanged: Qt.callLater(win.syncBlur)
                onBannerChanged: banner ? (out.stop(), arrive.restart()) : (arrive.stop(), out.restart())
                Component.onCompleted: if (banner) arrive.restart()
                MotionAnimation { id: arrive; target: b; property: "p"; to: 1; role: "panel" }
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
