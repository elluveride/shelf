import QtQuick
import ShelfKit
import ShelfShell

// One clickable menu title. Click opens/closes; while any menu is open, hovering switches (macOS behaviour).
Item {
    id: t
    required property var host
    property string menu
    property string label
    readonly property string accessibleName: label || (menu === "apple" ? "Apple" : "")
    property bool bold: false
    property real room: Infinity          // the app's name is cut to this when the bar is too narrow (Overflow.js)
    property bool holdsOpen: false        // the menu that is open is one of those folded into this title
    property real content: label ? txt.width : Tokens.menuBarLogoInk   // what the highlight goes around
    function menuLeft() { return mapToItem(null, host.mirrored ? hl.x + hl.width : hl.x, 0).x }   // its menu hangs from the highlight's left end (mirrored: the right one)
    default property alias extra: holder.data
    implicitWidth: (label ? txt.implicitWidth : 0) + 16
    width: Math.min(implicitWidth, room)
    height: parent ? parent.height : Tokens.menuBarHeight
    readonly property bool open: host.popups && (ShellState.openMenu === menu || holdsOpen)
    onImplicitWidthChanged: host.arrange()
    onOpenChanged: if (open && visible) ShellState.menuX = t.menuLeft()  // also for keyboard/D-Bus opens

    FontMetrics { id: body; font: Tokens.bodyFont }
    Rectangle {
        id: hl
        anchors.centerIn: parent
        anchors { verticalCenterOffset: Tokens.menuBarTitleDrop; horizontalCenterOffset: Tokens.menuBarTitleShift }
        width: t.content + 2 * Tokens.menuBarTitlePad
        height: parent.height - 4
        radius: height / 2
        color: t.host.highlight
        visible: t.open
    }
    Text {
        id: txt
        anchors.horizontalCenter: parent.horizontalCenter
        // the app's bold name on one line with the menus, whose font has another height
        y: Math.floor((t.height - body.height) / 2) + body.ascent - baselineOffset + (t.host.fine ? Tokens.labelDrop : 0)
        width: Math.min(implicitWidth, t.width - 16)
        elide: Text.ElideRight
        visible: !!t.label
        text: t.label
        font: t.bold ? Tokens.appMenuFont : Tokens.bodyFont
        color: t.host.ink
    }
    Item { id: holder; anchors.fill: parent }
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        function openHere() {
            ShellState.menuX = t.menuLeft()
            ShellState.openMenu = t.menu
            ShellState.menuBarFocused = false
        }
        onPressed: t.open && !ShellState.menuBarFocused ? (ShellState.openMenu = "") : openHere()
        // press, drag and release: along the bar to the other titles, down into the open menu
        onPositionChanged: (m) => { if (pressed) t.host.dragMenus(t.mapToItem(null, m.x, m.y), false) }
        onReleased: (m) => t.host.dragMenus(t.mapToItem(null, m.x, m.y), true)
        onEntered: if (t.host.popups && ShellState.openMenu !== "" && !ShellState.menuBarFocused && !t.open) openHere()
    }
}
