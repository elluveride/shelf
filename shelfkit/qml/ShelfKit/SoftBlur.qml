import QtQuick
import ShelfKit

// Layer effect for content that sharpens out of a blur (or blurs away). Only switch the layer on while it moves: a
// layer is a texture of the item's size.
//   Item { layer.enabled: soft > 0; layer.mipmap: true; layer.effect: SoftBlur { radius: soft * Tokens.centerPanelBlurRadius } }
ShaderEffect {
    property var source
    property real radius: 0
    property real front: -1              // lines below this y are still blurred and transparent; < 0: all shown
    property real frontSoft: Tokens.centerPanelRevealSoft
    property real frontBlur: Tokens.centerPanelRevealBlur
    property real fadeLeft: 0
    property real fadeRight: 0
    readonly property real pixelRatio: Screen.devicePixelRatio
    readonly property size itemSize: Qt.size(width, height)
    readonly property size fadeEnds: Qt.size(fadeLeft, fadeRight)
    fragmentShader: "qrc:/shelfkit/shaders/softblur.frag.qsb"
}
