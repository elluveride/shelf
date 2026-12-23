import QtQuick
import ShelfKit

// Seven turning dots: Jarvis is working (macOS 27's Siri ring). `open` 0..1 spreads them out of a single dot.
// It only turns while visible; with Reduce motion it stands still.
ShaderEffect {
    id: ring
    property bool running: visible
    property real open: 1
    property real size: 1                // 1 = the thinking capsule's ring
    property real phase: 0
    readonly property real side: width
    readonly property real ring: Tokens.jarvisRingRadius * size
    readonly property real dotMin: Tokens.jarvisRingDotMin * size
    readonly property real dotMax: Tokens.jarvisRingDotMax * size
    width: Tokens.jarvisRingItem * size; height: width
    fragmentShader: "qrc:/shelfkit/shaders/dotring.frag.qsb"
    MotionAnimation on phase {
        from: 0; to: 1; duration: Tokens.jarvisRingCycleMs; curve: "linear"
        loops: Animation.Infinite; running: ring.running && !Tokens.reduceMotion
    }
}
