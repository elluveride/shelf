import QtQuick
import ShelfKit

// Smooth mouse-wheel scrolling for a Finder view (Flickable). Qt Quick applies each wheel notch as an instant jump
// (~60 px), which on a 200 Hz display reads as stutter; macOS glides. Notches here retarget one short ease-out
// animation, so fast spins accumulate instead of queueing. Touchpads (pixel deltas) keep Flickable's native 1:1
// scrolling and momentum.
//   SmoothWheel { flick: someListView }            (vertical)
//   SmoothWheel { flick: strip; horizontal: true }  (horizontal strip: vertical wheel scrolls sideways)
WheelHandler {
    id: wh
    required property Flickable flick
    property bool horizontal: false
    target: null
    parent: flick
    readonly property real minPos: horizontal ? flick.originX - flick.leftMargin : flick.originY - flick.topMargin
    readonly property real maxPos: horizontal
        ? Math.max(minPos, flick.originX + flick.contentWidth + flick.rightMargin - flick.width)
        : Math.max(minPos, flick.originY + flick.contentHeight + flick.bottomMargin - flick.height)
    onWheel: (ev) => {
        // touchpads/precision devices: let the Flickable handle pixel deltas natively
        if (ev.pixelDelta.x !== 0 || ev.pixelDelta.y !== 0 || (ev.angleDelta.y % 120 !== 0 && ev.angleDelta.x % 120 !== 0)) {
            ev.accepted = false
            return
        }
        const delta = horizontal ? (ev.angleDelta.x !== 0 ? ev.angleDelta.x : ev.angleDelta.y) : ev.angleDelta.y
        if (delta === 0) { ev.accepted = false; return }
        const from = anim.running ? anim.to : (horizontal ? flick.contentX : flick.contentY)
        const to = Math.max(minPos, Math.min(maxPos, from - delta / 120 * Tokens.finderWheelStep))
        flick.cancelFlick()
        anim.stop()
        anim.property = horizontal ? "contentX" : "contentY"
        anim.to = to
        anim.start()
        ev.accepted = true
    }
    property NumberAnimation anim: NumberAnimation {
        target: wh.flick
        duration: Tokens.finderWheelMs
        easing.type: Easing.OutCubic
    }
}
