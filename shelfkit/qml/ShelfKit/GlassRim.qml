import QtQuick
import ShelfKit

// Directional Liquid Glass rim (see shaders/glassrim.frag). Overlay it on a glass shape of the same radius.
ShaderEffect {
    id: rim
    property real radius: Math.min(width, height) / 2
    property real rimWidth: 1.5
    property real glowWidth: 7
    property real base: 0.22
    property real strength: 0.78
    property real glow: 0.10
    property color color: "white"
    readonly property size itemSize: Qt.size(width, height)
    fragmentShader: "qrc:/shelfkit/shaders/glassrim.frag.qsb"
}
