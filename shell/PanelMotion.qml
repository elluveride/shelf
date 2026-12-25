import QtQuick
import ShelfKit

// Open/close motion of a shell panel whose glass the compositor draws (macOS: Spotlight and other glass panels
// zoom + fade in with the spring and fade out quickly; menus only fade). Drives the content item's opacity and a
// Scale transform, and hands the same values to shelf-glass (LayerShell.setGlassMotion) so the blur behind the
// panel fades and zooms with it instead of staying at full strength.
//
//   PanelMotion { id: motion; window: sp; target: stage; open: ShellState.spotlightOpen; origin: Qt.point(x, y) }
//   Window { visible: motion.shown }    // stays mapped until the close fade has finished
QtObject {
    id: m
    property var window                     // the QQuickWindow (layer surface) holding the glass
    property Item target                    // the item that fades and zooms (gets opacity + transform)
    property bool open: false
    property string inRole: popover ? "popoverFade" : "appear"        // MotionAnimation roles (Tokens.motionDuration)
    property string zoomRole: popover ? "popoverGrow" : inRole
    property string outRole: popover ? "popoverOut" : "dismiss"
    property string fadeCurve: popover ? "easeInOut" : "easeOut"    // curves of the ways in and out (a role that is a spring has a curve of its name)
    property string zoomCurve: popover ? "popoverGrow" : "spring"
    property string outCurve: popover ? "ballisticDown" : "easeOut"
    // Centre panels (Spotlight, Jarvis, Apps, voice pill, Write with Jarvis; motion.$center): they appear slightly too
    // large and settle down to size, and blur away in place. Bind the content's SoftBlur to `soft`.
    property bool center: false
    property real soft: 0                   // 0 = sharp .. 1 = blurred
    // A popover grows out of the tip of its tail and shrinks back towards it (motion.$popover). `origin` = the tip.
    property bool popover: false
    property real scaleFrom: center ? Tokens.centerScaleFrom : popover ? Tokens.popoverScaleFrom : Tokens.appearScaleFrom   // 1: fade only (menus)
    property real scaleOut: popover ? Tokens.popoverScaleOut : 1   // zoom at the end of the close (1: fade only)
    property point origin: Qt.point(-1, -1) // zoom centre in target coordinates; negative = target centre
    property bool glass: true               // push the motion to shelf-glass
    // While it fades out the surface is still mapped: let clicks and keys through to whatever is below (a click on
    // a window right after closing a menu must not be eaten). keyboard = the mode restored on open ("" = leave it).
    property bool passInput: true
    property string keyboard: "exclusive"

    // Start the clock with the first frame on screen. A panel that is built anew needs 50-100 ms until then; the fade had
    // run half its way by that time and the panel popped up. Centre panels always do this when their surface is not mapped.
    property bool fromFirstFrame: false
    property bool waiting: false
    function begin() { if (waiting) { waiting = false; limit.stop(); openAnim.restart() } }
    property Connections _frames: Connections { target: m.window; enabled: m.waiting; function onFrameSwapped() { m.begin() } }
    property Timer limit: Timer { interval: 150; onTriggered: m.begin() }   // no frame at all: never stay invisible

    // Gesture tracking (Apps pinch): while `tracking`, opacity/zoom follow trackProgress (0 closed .. 1 open) 1:1 with
    // no animation; when it ends the open/close motion continues from wherever the fingers left it.
    property bool tracking: false
    property real trackProgress: 0
    onTrackProgressChanged: if (tracking) follow()
    onTrackingChanged: {
        if (tracking) { waiting = false; openAnim.stop(); closeAnim.stop(); follow(); return }
        if (open) openAnim.restart(); else closeAnim.restart()
    }
    function follow() {
        opacity = trackProgress
        zoom = scaleFrom + (1 - scaleFrom) * trackProgress
        soft = Math.min(soft, 1 - trackProgress)   // taken up in the middle of closing: it sharpens again
    }
    readonly property bool shown: open || closeAnim.running || tracking
    readonly property bool settled: open && !openAnim.running && !waiting
    property real opacity: open ? 1 : 0
    property real zoom: 1

    readonly property point centre: origin.x < 0 || origin.y < 0
                                    ? Qt.point(target ? target.width / 2 : 0, target ? target.height / 2 : 0) : origin
    property Scale _scale: Scale { origin.x: m.centre.x; origin.y: m.centre.y; xScale: m.zoom; yScale: m.zoom }
    property Binding _opacity: Binding { target: m.target; property: "opacity"; value: m.opacity }

    property ParallelAnimation openAnim: ParallelAnimation {
        MotionAnimation { target: m; property: "opacity"; to: 1; role: m.center ? "centerFade" : m.inRole; curve: m.center ? "easeOut" : m.fadeCurve }
        MotionAnimation { target: m; property: "zoom"; to: 1; role: m.center ? "centerIn" : m.zoomRole; curve: m.center ? "ballisticUp" : m.zoomCurve }
        MotionAnimation { target: m; property: "soft"; to: 0; role: "centerFade"; curve: "easeOut" }
    }
    property ParallelAnimation closeAnim: ParallelAnimation {
        MotionAnimation { target: m; property: "opacity"; to: 0; role: m.center ? "centerOut" : m.outRole; curve: m.center ? "ballisticUp" : m.outCurve }
        MotionAnimation { target: m; property: "zoom"; to: m.scaleOut; role: m.center ? "centerOut" : m.outRole; curve: m.popover ? m.outCurve : "easeOut" }
        MotionAnimation { target: m; property: "soft"; to: m.center && !Tokens.reduceMotion ? 1 : 0; role: "centerOut"; curve: "easeOut" }
    }

    onOpenChanged: {
        if (passInput && window && !shellWindowed) {
            if (open) LayerShell.setInputRect(window, 0, 0, 0, 0)   // empty = no mask: the whole surface again
            else LayerShell.setInputRect(window, -1, -1, 1, 1)
            if (keyboard !== "") LayerShell.setKeyboard(window, open ? keyboard : "none")
        }
        if (open) {
            closeAnim.stop()
            const closed = opacity <= 0
            if (closed) { opacity = 0; zoom = scaleFrom; soft = 0 }   // from closed; a reopen mid-fade continues
            if (closed && fromFirstFrame) { opacity = 0.01; waiting = true }   // not 0: that would leave the drawing for later
            else if (center && window && !window.visible && !shellWindowed) waiting = true   // so short that mapping the surface ate its start
            push()                                          // before the surface maps
            if (waiting) limit.restart()
            else openAnim.restart()
        } else {
            waiting = false
            limit.stop()
            openAnim.stop()
            closeAnim.restart()
        }
    }
    onOpacityChanged: Qt.callLater(push)
    onZoomChanged: Qt.callLater(push)
    onTargetChanged: if (target) target.transform = [_scale]
    Component.onCompleted: {
        if (target) target.transform = [_scale]
        push()
    }

    property Connections _moving: Connections { target: LayerShell; function onPopupsMoving() { if (!m.open) m.closeAnim.complete() } }

    // window coordinates of the zoom centre (the surface's blur rects are in window coordinates)
    function push() {
        if (!glass || !window || !target) return
        const c = target.mapToItem(null, centre.x, centre.y)
        LayerShell.setGlassMotion(window, opacity, zoom, c.x, c.y, center)
    }
}
