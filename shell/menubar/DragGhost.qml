import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// A menu bar item that was dragged off the bar (Cmd+drag): its picture under the pointer, with a round x when letting go
// removes it. A click-through surface of its own, because the bar's ends at the bar. Made for one drag.
Window {
    id: g
    property url picture
    property size itemSize
    property point at                // centre, in screen coordinates
    property bool removes: false
    property bool out: false         // off the bar: shown
    signal finished()
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-menubaritem"
    visible: false
    Component.onCompleted: {
        LayerShell.configure(g, "shelf-menubaritem", ["top", "bottom", "left", "right"], -1, "overlay", "none")
        LayerShell.setInputRect(g, -1, -1, 1, 1)
        visible = true
    }
    // let go: it shrinks and fades where it is
    function vanish() { goneAnim.restart() }

    Item {
        id: icon
        property real gone: 0
        x: g.at.x - width / 2; y: g.at.y - height / 2
        width: g.itemSize.width; height: g.itemSize.height
        visible: g.out
        opacity: 1 - gone
        scale: Tokens.reduceMotion ? 1 : 1 - 0.5 * gone
        MotionAnimation { id: goneAnim; target: icon; property: "gone"; to: 1; role: "dismiss"; curve: "easeIn"; onFinished: g.finished() }
        Image { anchors.fill: parent; source: g.picture }
        Rectangle {
            visible: g.removes
            anchors { horizontalCenter: parent.right; verticalCenter: parent.top }
            width: Tokens.menuBarDragBadge; height: width; radius: width / 2
            color: Tokens.ccBadge
            SFSymbol { anchors.centerIn: parent; name: "xmark"; pointSize: parent.width * 0.5; color: "white" }
        }
    }
}
