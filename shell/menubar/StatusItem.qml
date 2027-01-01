import QtQuick
import ShelfKit
import ShelfShell

// Another app's menu bar extra (StatusItems): a monochrome icon whose menu opens like the bar's own menus.
Item {
    id: s
    required property var host
    required property var modelData
    readonly property string itemId: "tray:" + modelData.id
    readonly property bool wanted: true
    Accessible.role: Accessible.ButtonMenu
    Accessible.name: modelData.title
    property bool folded: false      // behind the chevron (Overflow.js)
    visible: !folded
    Component.onCompleted: host.arrange()
    onItemIdChanged: host.arrange()
    Behavior on x { enabled: s.host.arranging && s.host.dragItem !== s; MotionAnimation { role: "reorder"; curve: "easeOut" } }
    readonly property string menu: "status:" + modelData.key
    readonly property bool open: host.popups && ShellState.openMenu === menu
    implicitWidth: Tokens.menuBarStatusItemWidth
    height: parent ? parent.height : Tokens.menuBarHeight
    function hex(v) { return ("0" + Math.round(v * 255).toString(16)).slice(-2) }

    Rectangle {
        anchors.centerIn: parent
        width: parent.width; height: parent.height - 4
        radius: height / 2
        color: s.host.highlight
        visible: s.open || ma.pressed
    }
    Image {
        anchors.centerIn: parent
        width: Tokens.menuBarStatusItemIcon; height: width
        visible: s.modelData.hasIcon
        fillMode: Image.PreserveAspectFit
        smooth: true; mipmap: true; cache: false
        sourceSize: Qt.size(2 * width, 2 * height)
        source: visible ? "image://statusitem/" + s.modelData.key + "/" + s.hex(s.host.ink.r) + s.hex(s.host.ink.g) + s.hex(s.host.ink.b)
                          + s.hex(s.host.ink.a) + "/" + s.modelData.rev : ""
    }
    SFSymbol {   // an item without an icon still has to be reachable
        anchors.centerIn: parent
        visible: !s.modelData.hasIcon
        name: "square.dashed"; color: s.host.ink; pointSize: 13
    }
    Rectangle {   // the app asks for attention
        visible: s.modelData.attention
        x: parent.width / 2 + Tokens.menuBarStatusItemIcon / 2 - width / 2; y: (parent.height - Tokens.menuBarStatusItemIcon) / 2 - 1
        width: Tokens.menuBarStatusItemDot; height: width; radius: width / 2
        color: Tokens.accent
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        function openHere() {
            ShellState.menuX = s.mapToItem(null, s.host.mirrored ? s.width : 0, 0).x
            ShellState.openMenu = s.menu
        }
        onEntered: if (s.host.popups && ShellState.openMenu !== "" && ShellState.openMenu !== "context" && !s.open && s.modelData.hasMenu) openHere()
        onPressed: (m) => {
            const p = s.mapToItem(null, m.x, m.y)
            if (m.button === Qt.MiddleButton) StatusItems.secondaryActivate(s.modelData.key, p.x, p.y)
            else if (s.open) ShellState.openMenu = ""
            else if (s.modelData.hasMenu) openHere()
            else { ShellState.CloseAll(); StatusItems.activate(s.modelData.key, p.x, p.y) }
        }
        onPositionChanged: (m) => { if (pressed && s.open) { const p = s.mapToItem(null, m.x, m.y); ShellState.dragMenu(p.x, p.y, false) } }
        onReleased: (m) => { if (s.open) { const p = s.mapToItem(null, m.x, m.y); ShellState.dragMenu(p.x, p.y, true) } }
        onWheel: (w) => StatusItems.scroll(s.modelData.key, w.angleDelta.y)
    }
}
