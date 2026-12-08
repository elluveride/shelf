import QtQuick
import ShelfKit

// Traffic lights (IDEA.md 5.3, web/27/SPEC-window-chrome.md): Golden Gate glass discs with a vertical body
// gradient, glyphs on group hover, the pointed light grows by trafficLightHoverScale, grey when the window is
// inactive. shelf-decoration draws the full version (rim, arcs, glow) in C++ from shelf_tokens.h.
Item {
    id: root
    property bool active: true
    property bool zoomEnabled: true   // fixed-size windows (Calculator) grey out the zoom light (trafficGlass.disabled)
    signal closeClicked()
    signal minimizeClicked()
    signal zoomClicked(bool option)

    readonly property real d: Tokens.trafficLightDiameter
    readonly property var stops: Tokens.dark ? Tokens.trafficLightGradientDark : Tokens.trafficLightGradientLight
    width: Tokens.trafficLightFirstCenterX + 2 * Tokens.trafficLightSpacing + d / 2
    height: d

    HoverHandler { id: hover }

    Repeater {
        model: [
            { top: Tokens.trafficGlassCloseTop, mid: Tokens.trafficGlassCloseMid, bottom: Tokens.trafficGlassCloseBottom,
              glyph: Tokens.trafficGlassCloseGlyph, act: 0 },
            { top: Tokens.trafficGlassMinimizeTop, mid: Tokens.trafficGlassMinimizeMid, bottom: Tokens.trafficGlassMinimizeBottom,
              glyph: Tokens.trafficGlassMinimizeGlyph, act: 1 },
            { top: Tokens.trafficGlassZoomTop, mid: Tokens.trafficGlassZoomMid, bottom: Tokens.trafficGlassZoomBottom,
              glyph: Tokens.trafficGlassZoomGlyph, act: 2 }
        ]
        delegate: Rectangle {
            id: light
            required property var modelData
            required property int index
            readonly property bool disabled: modelData.act === 2 && !root.zoomEnabled
            readonly property bool lit: (root.active || hover.hovered) && !disabled
            readonly property color offTop: disabled ? Tokens.trafficGlassDisabledTop : Tokens.trafficGlassInactiveTop
            readonly property color offMid: disabled ? Tokens.trafficGlassDisabledMid : Tokens.trafficGlassInactiveMid
            readonly property color offBottom: disabled ? Tokens.trafficGlassDisabledBottom : Tokens.trafficGlassInactiveBottom
            x: Tokens.trafficLightFirstCenterX + index * Tokens.trafficLightSpacing - root.d / 2
            width: root.d; height: root.d; radius: root.d / 2
            scale: tap.hovered && !light.disabled ? Tokens.trafficLightHoverScale : 1
            Behavior on scale { NumberAnimation { duration: tap.hovered ? Tokens.trafficLightHoverInMs : Tokens.trafficLightHoverOutMs } }
            gradient: Gradient {
                GradientStop { position: 0; color: light.lit ? light.modelData.top : light.offTop }
                GradientStop { position: root.stops[0]; color: light.lit ? light.modelData.top : light.offTop }
                GradientStop { position: root.stops[1]; color: light.lit ? light.modelData.mid : light.offMid }
                GradientStop { position: root.stops[2]; color: light.lit ? light.modelData.bottom : light.offBottom }
                GradientStop { position: 1; color: light.lit ? light.modelData.bottom : light.offBottom }
            }
            Canvas {
                anchors.fill: parent
                visible: hover.hovered && !light.disabled
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    ctx.translate(width / 2, height / 2)
                    ctx.strokeStyle = ctx.fillStyle = light.modelData.glyph
                    ctx.lineCap = "round"
                    if (light.modelData.act === 0) {
                        const g = Tokens.trafficLightGlyphCrossHalf
                        ctx.lineWidth = Tokens.trafficLightGlyphCrossStroke
                        ctx.beginPath(); ctx.moveTo(-g, -g); ctx.lineTo(g, g); ctx.moveTo(-g, g); ctx.lineTo(g, -g); ctx.stroke()
                    } else if (light.modelData.act === 1) {
                        const g = Tokens.trafficLightGlyphMinusHalf
                        ctx.lineWidth = Tokens.trafficLightGlyphMinusStroke
                        ctx.beginPath(); ctx.moveTo(-g, 0); ctx.lineTo(g, 0); ctx.stroke()
                    } else {
                        const k = Tokens.trafficLightGlyphZoomCorner, l = Tokens.trafficLightGlyphZoomLeg
                        ctx.beginPath(); ctx.moveTo(-k, -k); ctx.lineTo(-k + l, -k); ctx.lineTo(-k, -k + l); ctx.closePath(); ctx.fill()
                        ctx.beginPath(); ctx.moveTo(k, k); ctx.lineTo(k - l, k); ctx.lineTo(k, k - l); ctx.closePath(); ctx.fill()
                    }
                }
            }
            HoverHandler { id: tap }
            TapHandler {
                enabled: !light.disabled
                onTapped: (pt, button) => {
                    if (light.modelData.act === 0) root.closeClicked()
                    else if (light.modelData.act === 1) root.minimizeClicked()
                    else root.zoomClicked(pt.modifiers & Qt.AltModifier)
                }
            }
        }
    }
}
