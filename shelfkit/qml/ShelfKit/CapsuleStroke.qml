import QtQuick
import ShelfKit

// The hairline around a toolbar capsule or a search field. At 2x in Light it is one device pixel just outside the shape, dark at the
// ends and faint along the top and bottom, as on Apple's stills (metrics.capsuleStroke); at 1x and in Dark `soft`, a point inside it.
Item {
    id: s
    property color soft
    property real radius: height / 2
    property real along: Tokens.capsuleStrokeTop
    property real ends: Tokens.capsuleStrokeSide
    readonly property bool fine: Screen.devicePixelRatio >= 2 && !Tokens.dark
    readonly property real hair: 1 / Screen.devicePixelRatio
    anchors.fill: parent
    Rectangle { anchors.fill: parent; visible: !s.fine; radius: s.radius; color: "transparent"; border.width: 1; border.color: s.soft }
    GlassRim {
        anchors { fill: parent; margins: -1.5 * s.hair }
        visible: s.fine
        radius: s.radius + 1.5 * s.hair
        lightX: 1; lightY: 0
        rimWidth: s.hair; glow: 0
        base: s.along; strength: s.ends - s.along
        color: "black"
    }
}
