import QtQuick
import ShelfKit

// The glass body of a centre panel: tint, rim and drop shadow over the blur shelf-glass draws for its rect
// (metrics.centerPanel, fitted to macOS 27). kind: "panel" = the medium-tint results / Apps panel, "pill" = the search
// pill and the thinking capsule (near-black at the top, clearing downward), "card" = the tall answer card, whose lower
// part is almost only blur. A pill growing into the card passes through every state in between (`grown` 0..1).
Item {
    id: glass
    property real radius: Tokens.spotlightPanelRadius
    property string kind: "panel"
    property real grown: kind === "card" ? 1 : 0

    readonly property bool reduced: Tokens.reduceTransparency
    readonly property var pillFill: reduced ? Tokens.centerPanelReducedPillFill : Tokens.centerPanelPillFill
    readonly property var cardFill: reduced ? Tokens.centerPanelReducedCardFill : Tokens.centerPanelCardFill
    readonly property var panelFill: reduced ? Tokens.centerPanelReducedPanelFill : Tokens.centerPanelPanelFill

    ShaderEffect {
        z: -1
        x: -margin; y: -margin
        width: glass.width + 2 * margin; height: glass.height + 2 * margin
        visible: glass.width > 0 && glass.height > 0
        // room for the shadow: 3 sigma and its offset
        readonly property real margin: Math.ceil(3 * Tokens.centerPanelShadowSigma + Tokens.centerPanelShadowY)
        readonly property real radius: glass.radius
        readonly property real tint: glass.kind === "panel" ? Tokens.centerPanelPanelTint / 255 : 0
        readonly property size panelSize: Qt.size(glass.width, glass.height)
        readonly property vector4d fill: {
            const mix = (a, b) => a + (b - a) * glass.grown
            const f = glass.kind === "panel" ? glass.panelFill : [0, 1, 2, 3].map((i) => mix(glass.pillFill[i], glass.cardFill[i]))
            return Qt.vector4d(f[0], f[1], f[2], f[3])
        }
        readonly property vector4d rim: {
            const r = glass.kind === "panel" ? Tokens.centerPanelPanelRim : Tokens.centerPanelPillRim
            return Qt.vector4d(r[0], r[1], r[2], r[3])
        }
        readonly property vector4d shadow: Qt.vector4d(Tokens.centerPanelShadowAlpha, Tokens.centerPanelShadowSigma, Tokens.centerPanelShadowY, 0)
        fragmentShader: "qrc:/shelfkit/shaders/centerpanel.frag.qsb"
    }
}
