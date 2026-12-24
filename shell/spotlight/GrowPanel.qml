import QtQuick
import ShelfKit

// A panel that grows out of the search pill (macOS 27, motion.$center): top edge fixed, from centerGrowFrom of its size
// about its top centre with a slightly underdamped spring, while it fades in and its content sharpens. It goes by
// blurring away in place. While it is up, a new `fullHeight` (another result set) only eases the height.
// Glass: hand `rect` to LayerShell.setBlurRects and `strength` to setGlassTileOpacity.
Item {
    id: g
    property bool wanted: false
    property bool mapped: true            // the surface is up (PanelMotion.shown): it comes in again on every open
    property real fullHeight: 0
    property real extraSoft: 0            // the surface's own close blur (PanelMotion.soft)
    default property alias content: inner.data

    readonly property bool present: mapped && (strength > 0 || wanted)
    property real strength: 0
    property real soft: 0
    property real grow: 0
    property real liveHeight: 0
    readonly property real zoom: Tokens.centerGrowFrom + (1 - Tokens.centerGrowFrom) * grow
    // whole pixels, the same for the drawn panel and its glass
    readonly property rect rect: {
        const w2 = 2 * Math.round(width * zoom / 2)
        return Qt.rect(Math.round((width - w2) / 2), 0, w2, Math.round(liveHeight * zoom))
    }
    visible: strength > 0
    height: liveHeight

    ParallelAnimation {
        id: comeIn
        MotionAnimation { target: g; property: "grow"; to: 1; role: "centerGrow"; curve: "centerGrow" }
        MotionAnimation { target: g; property: "strength"; to: 1; role: "centerSharpen"; curve: "easeInOut" }
        MotionAnimation { target: g; property: "soft"; to: 0; role: "centerSharpen"; curve: "easeInOut" }
    }
    ParallelAnimation {
        id: goAway
        MotionAnimation { target: g; property: "strength"; to: 0; role: "centerOut"; curve: "ballisticUp" }
        MotionAnimation { target: g; property: "soft"; to: Tokens.reduceMotion ? 0 : 1; role: "centerOut"; curve: "easeOut" }
    }
    MotionAnimation { id: resize; target: g; property: "liveHeight"; role: "centerResize"; curve: "centerResize" }

    function update() {
        if (wanted) {
            goAway.stop()
            if (strength <= 0) {
                resize.stop()
                liveHeight = fullHeight
                grow = 0
                soft = Tokens.reduceMotion ? 0 : 1
            } else if (liveHeight !== fullHeight && !(resize.running && resize.to === fullHeight)) {
                // still fading out, and the new content's height came before `wanted` did
                resize.to = fullHeight
                resize.restart()
            }
            comeIn.restart()
        } else {
            comeIn.stop()
            if (strength > 0) goAway.restart()
        }
    }
    onWantedChanged: if (mapped) update()
    onMappedChanged: {
        if (mapped) { update(); return }
        comeIn.stop(); goAway.stop(); resize.stop()
        strength = 0
    }
    Component.onCompleted: if (wanted && mapped) update()
    onFullHeightChanged: {
        if (!wanted) return
        if (strength <= 0) { resize.stop(); liveHeight = fullHeight; return }
        resize.to = fullHeight
        resize.restart()
    }

    GlassPanel {
        x: g.rect.x
        width: g.rect.width; height: g.rect.height
        opacity: g.strength
    }
    Item {   // the content at its real size, zoomed with the panel
        x: g.rect.x
        width: g.rect.width; height: g.rect.height
        opacity: g.strength
        clip: g.grow !== 1
        Item {
            id: inner
            width: g.width; height: g.liveHeight
            transform: Scale { xScale: g.zoom; yScale: g.zoom }
            readonly property real blur: Math.max(g.soft, g.extraSoft)
            layer.enabled: blur > 0
            layer.mipmap: true
            layer.effect: SoftBlur { radius: inner.blur * Tokens.centerPanelBlurRadius }
        }
    }
}
