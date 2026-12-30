import QtQuick
import ShelfKit

// Pages that go back and forward with two fingers on a touchpad (SwipeArea, shelfkit/src/swipearea.h). What is inside is the page:
//   SwipePages { canGoBack: win.canGoBack; canGoForward: win.canGoForward; onBack: win.back(); onForward: win.forward(); Browser {} }
// The page goes with the fingers as a picture of itself, off to the side; an arrow in the room it leaves says where it goes. Let go
// far enough along (or with a flick), the app goes to the other page, which is seen from then on behind the picture that
// leaves; let go early, the picture comes back and nothing has happened. Reduce Motion: only the page change.
SwipeArea {
    id: s
    default property alias pages: page.data
    readonly property alias page: page
    signal back()
    signal forward()

    property int way: 0             // 1 = back (to the right), -1 = forward
    property real shift: 0
    property bool turned: false     // the app is at the other page already
    readonly property bool busy: way !== 0
    onStarted: (w) => {
        settle.stop()
        turned = false
        shift = 0
        way = w
    }
    onMoved: (by) => shift = by
    onEnded: (go) => {
        turned = go
        if (go) { if (way > 0) back(); else forward() }
        if (Tokens.reduceMotion) { rest(); return }
        settle.to = go ? way * width : 0
        settle.start()
    }
    function rest() { way = 0; shift = 0; turned = false }
    MotionAnimation { id: settle; target: s; property: "shift"; role: "panel"; onFinished: s.rest() }
    onWidthChanged: if (settle.running) settle.complete()

    readonly property bool drawn: busy && !Tokens.reduceMotion
    Item {   // the page itself: all of it, or what the picture has left free
        id: window
        readonly property real free: s.drawn ? (s.turned ? Math.abs(s.shift) : 0) : s.width
        x: s.drawn && s.way < 0 ? s.width - free : 0
        width: free; height: s.height
        clip: s.drawn
        Item { id: page; x: -window.x; width: s.width; height: s.height }
    }
    Rectangle {
        objectName: "swipeArrow"
        visible: s.drawn && !s.turned
        readonly property real there: Math.min(1, Math.abs(s.shift) / (s.width * Tokens.swipeCommit))
        width: Tokens.swipeArrow; height: width; radius: width / 2
        x: s.way > 0 ? Math.min(Tokens.swipeArrowInset, Math.abs(s.shift) - width) : s.width - width - Math.min(Tokens.swipeArrowInset, Math.abs(s.shift) - width)
        y: (s.height - height) / 2
        opacity: there
        color: there === 1 ? Tokens.accent : Tokens.swipeArrowFill
        SFSymbol {
            anchors.centerIn: parent
            name: s.way > 0 ? "chevron.left" : "chevron.right"
            pointSize: Tokens.swipeArrowGlyph
            color: parent.there === 1 ? "white" : Tokens.labelSecondary
        }
    }
    Item {
        visible: s.drawn
        x: s.shift
        width: s.width; height: s.height
        // taken once, when the fingers have set out; `live` in between lets go of the texture
        ShaderEffectSource { objectName: "swipePicture"; anchors.fill: parent; sourceItem: s.drawn ? page : null; live: !s.drawn }
        Rectangle {   // the edge it leaves with
            x: s.way > 0 ? -width : s.width
            width: Tokens.swipeEdgeWidth; height: parent.height
            opacity: Math.min(1, Math.abs(s.shift) / width)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: s.way > 0 ? 1 : 0; color: Tokens.separator }
                GradientStop { position: s.way > 0 ? 0 : 1; color: "transparent" }
            }
        }
    }
}
