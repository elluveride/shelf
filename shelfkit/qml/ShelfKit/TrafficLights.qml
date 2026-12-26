import QtQuick
import ShelfKit

// Traffic lights (IDEA.md 5.3, web/27/SPEC-window-chrome.md): Golden Gate glass discs with a vertical body
// gradient, glyphs on group hover, the pointed light grows by trafficLightHoverScale, grey when the window is
// inactive. shelf-decoration draws the full version (rim, arcs, glow) in C++ from shelf_tokens.h.
Item {
    id: root
    readonly property bool keyboardSkip: true   // Cmd+W and Cmd+M do these; a screen reader still finds them
    property bool active: true
    property bool zoomEnabled: true   // fixed-size windows (Calculator) grey out the zoom light (trafficGlass.disabled)
    property bool minimizeEnabled: true   // panels that only close (About)
    signal closeClicked()
    signal minimizeClicked()
    signal zoomClicked(bool option)
    // How far the close light's hit area reaches left of the group and the lights' reach above it. On macOS the
    // window corner itself closes: a click left of (or above) the red disc lands on it instead of falling through to
    // a window drag. The default reaches past the window's edges for any inset the lights have (Finder's and Settings'
    // sit inside floating sidebars); the part outside the window simply never gets input.
    property real leadingReach: Tokens.trafficLightReach
    property real topReach: Tokens.trafficLightReach

    readonly property real d: Tokens.trafficLightDiameter
    readonly property var stops: Tokens.dark ? Tokens.trafficLightGradientDark : Tokens.trafficLightGradientLight
    width: Tokens.trafficLightFirstCenterX + 2 * Tokens.trafficLightSpacing + d / 2
    height: d

    // resting on the green light, or holding it, opens the tile menu (Move & Resize, Fill & Arrange, Full Screen)
    TileMenuTrigger { id: tileMenu }

    // group hover (glyphs on all three lights) covers the hit cells, not just the discs
    HoverHandler { id: hover; margin: 4 }

    Repeater {
        model: [
            { top: Tokens.trafficGlassCloseTop, mid: Tokens.trafficGlassCloseMid, bottom: Tokens.trafficGlassCloseBottom,
              glyph: Tokens.trafficGlassCloseGlyph, act: 0 },
            { top: Tokens.trafficGlassMinimizeTop, mid: Tokens.trafficGlassMinimizeMid, bottom: Tokens.trafficGlassMinimizeBottom,
              glyph: Tokens.trafficGlassMinimizeGlyph, act: 1 },
            { top: Tokens.trafficGlassZoomTop, mid: Tokens.trafficGlassZoomMid, bottom: Tokens.trafficGlassZoomBottom,
              glyph: Tokens.trafficGlassZoomGlyph, act: 2 }
        ]
        // Each light sits in a hit cell one light-spacing wide and a few points taller than the disc, so the three
        // cells tile without gaps (shelf-decoration does the same). A MouseArea, not a TapHandler: it takes the press
        // exclusively, so a window-drag area underneath never sees it.
        delegate: Item {
            id: cell
            required property var modelData
            required property int index
            readonly property bool disabled: (modelData.act === 2 && !root.zoomEnabled) || (modelData.act === 1 && !root.minimizeEnabled)
            readonly property real centerX: Tokens.trafficLightFirstCenterX + index * Tokens.trafficLightSpacing
            readonly property real lead: index === 0 ? root.leadingReach : 0
            x: centerX - Tokens.trafficLightSpacing / 2 - lead
            y: -root.topReach
            width: Tokens.trafficLightSpacing + lead
            height: root.topReach + root.d + 6
            Rectangle {
                id: light
                readonly property var modelData: cell.modelData
                readonly property bool disabled: cell.disabled
                readonly property bool lit: (root.active || hover.hovered) && !disabled
                readonly property color offTop: disabled ? Tokens.trafficGlassDisabledTop : Tokens.trafficGlassInactiveTop
                readonly property color offMid: disabled ? Tokens.trafficGlassDisabledMid : Tokens.trafficGlassInactiveMid
                readonly property color offBottom: disabled ? Tokens.trafficGlassDisabledBottom : Tokens.trafficGlassInactiveBottom
                x: cell.centerX - cell.x - root.d / 2
                y: root.topReach
                width: root.d; height: root.d; radius: root.d / 2
                border.width: disabled && Tokens.trafficGlassDisabledRim.a > 0 ? 1 : 0   // Light: the fill alone vanishes on the window
                border.color: Tokens.trafficGlassDisabledRim
                scale: tap.containsMouse && !light.disabled ? Tokens.trafficLightHoverScale : 1
                Behavior on scale { MotionAnimation { duration: tap.containsMouse ? Tokens.trafficLightHoverInMs : Tokens.trafficLightHoverOutMs; curve: "easeOut" } }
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
            }
            MouseArea {
                id: tap
                readonly property string accessibleName: ["Close", "Minimize", "Zoom"][cell.index]
                objectName: ["trafficClose", "trafficMinimize", "trafficZoom"][cell.index]
                anchors.fill: parent
                hoverEnabled: true
                enabled: !cell.disabled
                function anchorMenu() { tileMenu.anchor = light.mapToItem(null, light.width / 2, light.height) }
                onContainsMouseChanged: if (cell.modelData.act === 2) { anchorMenu(); tileMenu.hover(containsMouse) }
                property bool swallow: false   // the press opened the tile menu: letting go isn't a click
                onPressed: (m) => { m.accepted = true; swallow = false; if (cell.modelData.act === 2) { anchorMenu(); tileMenu.press() } }
                onReleased: if (cell.modelData.act === 2) swallow = tileMenu.release()
                onCanceled: if (cell.modelData.act === 2) tileMenu.release()
                onClicked: (m) => {
                    if (swallow) return
                    if (cell.modelData.act === 0) root.closeClicked()
                    else if (cell.modelData.act === 1) root.minimizeClicked()
                    else root.zoomClicked(m.modifiers & Qt.AltModifier)
                }
            }
        }
    }
}
