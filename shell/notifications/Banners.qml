import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Banner stack, top-right 8 pt under the menu bar (IDEA.md 5.6). One tiled "shelf-banner" glass surface sized to
// the stack, so clicks outside it reach the desktop.
Window {
    id: win
    width: Tokens.bannerWidth + 16
    height: Math.max(1, col.height + 12)
    color: "transparent"
    title: "shelf-banner"
    visible: false

    Component.onCompleted: {
        LayerShell.configure(win, "shelf-banner", ["top", "right"], -1, "overlay", "none",
                             { top: Tokens.menuBarHeight + Tokens.bannerTopGap - 6, right: 6 })
        visible = Qt.binding(() => (NotificationsModel.bannerCount > 0 || win.leaving > 0) && !ShellState.notificationCenterOpen)
    }
    property int leaving: 0   // banners still sliding out
    function syncBlur() {
        const rects = []
        for (let i = 0; i < col.children.length; ++i) {
            const c = col.children[i]
            if (c.isTile && c.visible && c.height > 0) rects.push(Qt.rect(col.x + c.x + (c.slide || 0), col.y + c.y, c.width, c.height))
        }
        LayerShell.setBlurRects(win, rects)
    }
    onVisibleChanged: if (visible) Qt.callLater(syncBlur)

    Column {
        id: col
        x: 10; y: 6
        spacing: 8
        onHeightChanged: Qt.callLater(win.syncBlur)
        Repeater {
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
                onBannerChanged: banner ? (out.stop(), arrive.restart()) : (arrive.stop(), out.restart())
                Component.onCompleted: if (banner) arrive.restart()
                MotionAnimation { id: arrive; target: b; property: "p"; to: 1; role: "panel" }
                MotionAnimation {
                    id: out; target: b; property: "p"; to: 0; role: "appear"; curve: "easeIn"
                    onRunningChanged: if (running !== b.counted) { b.counted = running; win.leaving += running ? 1 : -1 }
                }
                property bool counted: false
                Component.onDestruction: if (counted) win.leaving -= 1
            }
        }
    }
}
