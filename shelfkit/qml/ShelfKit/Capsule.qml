import QtQuick
import ShelfKit

// Client-side layers of a glass capsule/tile (tint + specular + lower shade + rim) for surfaces whose blur
// shelf-glass draws. One shaped Rectangle with a vertical gradient, so every layer follows the same corner radius
// (a separate short highlight Rectangle would get its radius clamped to half its height and poke out).
// `clear` = the glassier Control Center / HUD variant (Ars: Golden Gate keeps the clearer glass only there).
Rectangle {
    id: c
    property bool clear: false
    property color tint: clear ? Tokens.ccTileTint : Tokens.glassTint
    property bool pressed: false
    readonly property color base: pressed ? Qt.darker(tint, 1.15) : tint
    readonly property real spec: clear ? 0.16 : 0.10
    readonly property real fade: Math.min(0.5, Tokens.glassSpecularFade / Math.max(1, height))

    radius: Math.min(width, height) / 2
    // directional rim (ref 04: bright top-left / bottom-right edges); the clear variant catches more light
    GlassRim {
        anchors.fill: parent
        radius: c.radius
        rimWidth: c.clear ? 1.5 : 1.0
        base: c.clear ? 0.24 : 0.16
        strength: c.clear ? 0.8 : 0.42
        glow: c.clear ? 0.10 : 0.05
        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.85) : "white"
    }
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.rgba(Math.min(1, c.base.r + c.spec), Math.min(1, c.base.g + c.spec),
                                                      Math.min(1, c.base.b + c.spec), Math.min(1, c.base.a + c.spec)) }
        GradientStop { position: c.fade; color: c.base }
        GradientStop { position: 0.6; color: c.base }
        GradientStop { position: 1.0; color: Qt.rgba(c.base.r * 0.94, c.base.g * 0.94, c.base.b * 0.94, c.base.a + (c.clear ? 0.05 : 0.03)) }
    }
}
