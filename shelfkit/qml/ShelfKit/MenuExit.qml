import QtQuick

// Popup exit transition for in-window menus: the macOS menu close fade (motion.menuOutMs). See MenuEnter.qml.
Transition {
    MotionAnimation { property: "opacity"; to: 0; role: "menuOut"; curve: "easeOut" }
}
