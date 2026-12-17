import QtQuick

// Popup enter transition for in-window menus (Qt Quick Controls Popup: Finder's context/Actions menus, Settings
// pop-up buttons, portal panel menus), matching the shell's menus: a quick fade, no zoom (macOS menus don't scale).
//   C.Popup { enter: MenuEnter {}; exit: MenuExit {} }
Transition {
    MotionAnimation { property: "opacity"; from: 0; to: 1; role: "menuIn"; curve: "easeOut" }
}
