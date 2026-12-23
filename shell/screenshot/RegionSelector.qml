import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Cmd+Shift+4 (IDEA.md 5.12): crosshair with live coordinates; drag a rectangle to capture it, Space switches to
// window capture (KWin highlights windows, click one), Esc cancels. No dimming: macOS leaves the screen as is.
Window {
    id: sel
    property bool live: true   // OnDemand: complete and allowed to open
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-screenshot"
    visible: false
    property point start
    property point cur
    property bool dragging: false

    Component.onCompleted: {
        LayerShell.configure(sel, "shelf-screenshot", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => sel.live && Screenshots.selecting)
    }
    onVisibleChanged: if (visible) { dragging = false; keys.forceActiveFocus() }

    readonly property rect area: Qt.rect(Math.min(start.x, cur.x), Math.min(start.y, cur.y),
                                         Math.abs(cur.x - start.x), Math.abs(cur.y - start.y))
    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: Screenshots.cancelSelection()
        Keys.onSpacePressed: if (!sel.dragging) Screenshots.captureWindowUnderCursor()
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.CrossCursor
        onPositionChanged: (m) => sel.cur = Qt.point(m.x, m.y)
        onPressed: (m) => { sel.start = Qt.point(m.x, m.y); sel.cur = sel.start; sel.dragging = true }
        onReleased: {
            sel.dragging = false
            const a = sel.area
            const g = sel.screen ? Qt.point(sel.screen.virtualX, sel.screen.virtualY) : Qt.point(0, 0)
            Screenshots.captureArea(a.x + g.x, a.y + g.y, a.width, a.height)
        }
    }
    // selection: light fill + 1 px border, like macOS
    Rectangle {
        visible: sel.dragging
        x: sel.area.x; y: sel.area.y; width: sel.area.width; height: sel.area.height
        color: Qt.rgba(1, 1, 1, 0.12)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.85)
    }
    // size readout next to the pointer
    Rectangle {
        visible: mouse.containsMouse || sel.dragging   // only on the display the pointer is on
        x: sel.cur.x + 12; y: sel.cur.y + 12
        width: readout.implicitWidth + 10; height: readout.implicitHeight + 4
        radius: 4
        color: Qt.rgba(0, 0, 0, 0.55)
        Text {
            id: readout
            anchors.centerIn: parent
            text: sel.dragging ? Math.round(sel.area.width) + " × " + Math.round(sel.area.height)
                               : Math.round(sel.cur.x) + ", " + Math.round(sel.cur.y)
            font: Tokens.caption1StyleFont
            color: "white"
        }
    }
}
