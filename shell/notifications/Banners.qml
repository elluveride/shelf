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
        visible = Qt.binding(() => NotificationsModel.bannerCount > 0 && !ShellState.notificationCenterOpen)
    }
    function syncBlur() {
        const rects = []
        for (let i = 0; i < col.children.length; ++i) {
            const c = col.children[i]
            if (c.isTile && c.visible && c.height > 0) rects.push(Qt.rect(col.x + c.x, col.y + c.y, c.width, c.height))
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
            NotificationCard { isBanner: true; visible: banner }
        }
    }
}
