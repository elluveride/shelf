import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit

// macOS overlay scroller: a thin rounded thumb that shows while scrolling or hovered.
C.ScrollBar {
    id: sb
    policy: C.ScrollBar.AsNeeded
    padding: 2
    contentItem: Rectangle {
        implicitWidth: sb.hovered || sb.pressed ? 9 : 6
        implicitHeight: 6
        radius: width / 2
        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.35) : Qt.rgba(0, 0, 0, 0.35)
        opacity: sb.active || sb.hovered ? 1 : 0
        Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeInOut" } }
    }
    background: Item {}
}
