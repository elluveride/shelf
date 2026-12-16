import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit

// macOS overlay scroller: thin rounded thumb, shown while scrolling or hovered.
C.ScrollBar {
    id: sb
    policy: C.ScrollBar.AsNeeded
    padding: Tokens.appStoreScrollPadding
    contentItem: Rectangle {
        implicitWidth: sb.hovered || sb.pressed ? Tokens.appStoreScrollThumbHover : Tokens.appStoreScrollThumb
        implicitHeight: Tokens.appStoreScrollThumb
        radius: width / 2
        color: Tokens.appStoreScrollThumbColor
        opacity: sb.active || sb.hovered ? 1 : 0
        Behavior on opacity { MotionAnimation { duration: Tokens.appStoreFadeMs; curve: "easeInOut" } }
    }
    background: Item {}
}
