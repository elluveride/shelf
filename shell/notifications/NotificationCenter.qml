import QtQuick
import QtQuick.Window
import QtQuick.Controls
import ShelfKit
import ShelfShell

// Notification Center (IDEA.md 5.6): opened from the clock. Golden Gate style: no panel, floating glass cards on the
// right: notifications (newest first), then widgets. One tiled "shelf-nc" surface; click outside closes.
Window {
    id: nc
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-nc"
    visible: false
    property url wallpaper

    Component.onCompleted: {
        LayerShell.configure(nc, "shelf-nc", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.notificationCenterOpen)
    }
    onVisibleChanged: if (visible) { keys.forceActiveFocus(); slide.restart(); Qt.callLater(syncBlur) }
    function syncBlur() {
        const rects = []
        const walk = (item) => {
            for (let i = 0; i < item.children.length; ++i) {
                const c = item.children[i]
                if (!c.visible) continue
                if (c.isTile && c.height > 0) {
                    const p = c.mapToItem(nc.contentItem, 0, 0)
                    if (p.y < nc.height && p.y + c.height > 0) rects.push(Qt.rect(p.x, Math.max(0, p.y), c.width, Math.min(c.height, nc.height - p.y)))
                } else {
                    walk(c)
                }
            }
        }
        walk(column)
        LayerShell.setBlurRects(nc, rects)
    }

    MouseArea { anchors.fill: parent; onPressed: ShellState.notificationCenterOpen = false }
    Item { id: keys; focus: true; Keys.onEscapePressed: ShellState.notificationCenterOpen = false }

    Flickable {
        id: flick
        x: nc.width - width - 6
        y: Tokens.bannerTopGap - 6
        width: Tokens.bannerWidth + 16
        height: nc.height - y
        contentHeight: column.height + 20
        clip: false
        boundsBehavior: Flickable.DragOverBounds
        onContentYChanged: nc.syncBlur()
        NumberAnimation on x { id: slide; running: false; from: nc.width; to: nc.width - flick.width - 6; duration: 220; easing.type: Easing.OutCubic }
        onXChanged: nc.syncBlur()

        Column {
            id: column
            x: 10; y: 6
            spacing: 8
            onHeightChanged: Qt.callLater(nc.syncBlur)

            Item {   // header: "Notifications" + Clear
                width: Tokens.bannerWidth; height: 26
                visible: NotificationsModel.count > 0
                Text {
                    anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
                    text: "Notifications"
                    font: Tokens.title3StyleEmphasizedFont
                    color: "white"
                    style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.25)
                }
                Rectangle {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    width: clr.implicitWidth + 18; height: 22; radius: 11
                    color: Qt.rgba(1, 1, 1, 0.22)
                    Text { id: clr; anchors.centerIn: parent; text: "Clear All"; font: Tokens.subheadlineStyleEmphasizedFont; color: "white" }
                    TapHandler { onTapped: NotificationsModel.clearAll() }
                }
            }
            Repeater {
                model: NotificationsModel
                NotificationCard { }
            }
            Item { width: 1; height: 8 }
            Row {
                spacing: Tokens.widgetsGap
                CalendarWidget { wallpaper: nc.wallpaper; screenSize: Qt.size(nc.width, nc.height); span: 1 }
                WeatherWidget { wallpaper: nc.wallpaper; screenSize: Qt.size(nc.width, nc.height); span: 1 }
            }
        }
    }
}
