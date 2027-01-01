import QtQuick
import ShelfKit

// The scroll bars and the scrolling of a Flickable, one for every Shelf app (shelfkit/src/scrollcore.h; the Qt Widgets apps
// have the same in apps/common/widgets/overlayscroll.h). Put it into the view:
//   ListView { id: list; Scroller { of: list } }
// With bars that are always there, `gutter` is the room the vertical one takes at the right edge.
Item {
    id: s
    required property Flickable of
    property bool bars: true
    property real topInset: 0          // something of the app's lies over the content there
    property real bottomInset: 0
    readonly property real gutter: bars && engine.always && engine.vertical.scrollable ? Tokens.scrollerGutter : 0
    readonly property alias vertical: engine.vertical
    readonly property alias horizontal: engine.horizontal
    readonly property bool keyboardSkip: true
    parent: of
    anchors.fill: parent
    z: 100
    ScrollEngine { id: engine; flick: s.of }

    component Bar: Item {
        id: bar
        required property var axis
        property bool sideways: false
        readonly property real wide: Tokens.scrollerThicknessWide + 2 * Tokens.scrollerInset
        readonly property real thick: axis.wide ? Tokens.scrollerThicknessWide : Tokens.scrollerThickness
        property real drawn: thick
        Behavior on drawn { MotionAnimation { role: "scrollWiden"; curve: "easeOut" } }
        visible: s.bars && axis.scrollable
        opacity: axis.shown ? 1 : 0
        Behavior on opacity { MotionAnimation { role: "scrollFade"; curve: "easeInOut" } }
        Accessible.role: Accessible.ScrollBar
        Accessible.name: sideways ? qsTr("Horizontal scroll bar") : qsTr("Vertical scroll bar")
        Binding { target: bar.axis; property: "track"; value: (bar.sideways ? bar.width : bar.height) - 2 * Tokens.scrollerInset }
        Rectangle { anchors.fill: parent; visible: engine.always || bar.axis.wide; color: Tokens.scrollerTrack }
        Rectangle {
            readonly property real along: Tokens.scrollerInset + bar.axis.start
            x: bar.sideways ? along : bar.LayoutMirroring.enabled ? Tokens.scrollerInset : bar.width - Tokens.scrollerInset - bar.drawn
            y: bar.sideways ? bar.height - Tokens.scrollerInset - bar.drawn : along
            width: bar.sideways ? bar.axis.length : bar.drawn
            height: bar.sideways ? bar.drawn : bar.axis.length
            radius: bar.drawn / 2
            color: bar.axis.wide ? Tokens.scrollerKnobHover : Tokens.scrollerKnob
        }
        MouseArea {
            anchors.fill: parent
            enabled: bar.axis.shown       // a bar that isn't there takes no clicks
            hoverEnabled: true
            preventStealing: true
            function at(m) { return (bar.sideways ? m.x : m.y) - Tokens.scrollerInset }
            onContainsMouseChanged: bar.axis.hover(containsMouse)
            onPressed: (m) => bar.axis.press(at(m), !!(m.modifiers & Qt.AltModifier))
            onPositionChanged: (m) => { if (pressed) bar.axis.drag(at(m)) }
            onReleased: bar.axis.release()
            onCanceled: bar.axis.release()
        }
    }
    Bar {
        objectName: "verticalBar"
        axis: engine.vertical
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; topMargin: s.topInset
                  bottomMargin: s.bottomInset + (engine.horizontal.scrollable && engine.always ? wide : 0) }
        width: wide
    }
    Bar {
        objectName: "horizontalBar"
        axis: engine.horizontal
        sideways: true
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; rightMargin: s.gutter }
        height: wide
    }
}
