import QtQuick

// Popup exit transition for in-window menus: gone at once when dismissed, the macOS menu fade (motion.menuOutMs) after an
// item was chosen. See MenuEnter.qml, MenuBlink.qml.
Transition {
    id: t
    property bool chosen: false
    MotionAnimation { property: "opacity"; to: 0; role: t.chosen ? "menuOut" : "menuDismiss"; curve: "ballisticUp" }
}
