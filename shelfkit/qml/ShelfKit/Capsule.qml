import QtQuick
import ShelfKit

// Client-side layers of a glass capsule/tile (tint + rim + specular), for surfaces whose blur shelf-glass draws.
// `clear` = the glassier Control Center / HUD variant (Ars: Golden Gate keeps the clearer glass only there).
Item {
    id: c
    property real radius: Math.min(width, height) / 2
    property bool clear: false
    property color tint: clear ? Tokens.ccTileTint : Tokens.glassTint
    property bool pressed: false

    Rectangle {
        anchors.fill: parent
        radius: c.radius
        color: c.pressed ? Qt.darker(c.tint, 1.15) : c.tint
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, c.clear ? 0.38 : 0.22)   // bright rim: the refraction edge seen in ref 04
    }
    // specular: top highlight fading down
    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
        height: Math.min(parent.height * 0.5, Tokens.glassSpecularFade)
        radius: Math.max(0, c.radius - 1)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, c.clear ? 0.30 : 0.22) }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }
    // lower inner shade: gives the lens its depth
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        height: parent.height * 0.4
        radius: Math.max(0, c.radius - 1)
        gradient: Gradient {
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, c.clear ? 0.06 : 0.04) }
        }
    }
}
