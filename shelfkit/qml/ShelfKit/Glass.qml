import QtQuick
import ShelfKit

// Glass material, client side. The blur + saturation + edge lens are drawn by the shelf-glass KWin
// effect behind the surface (IDEA.md 4.3 layers 1 and 3). This item draws layers 2 and 4:
// tint, edge darkening and specular rim. Reduce Transparency swaps it all for a flat fill.
Item {
    id: glass
    property real radius: Tokens.popoverRadius
    property bool tinted: true   // menu bar "Show menu bar background" off => false (clear glass)

    Rectangle {
        id: fill
        anchors.fill: parent
        radius: glass.radius
        color: Tokens.reduceTransparency ? Tokens.windowBackground
              : glass.tinted ? Tokens.glassTint
              : Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, 0.12)
        // 1 px edge darkening
        border.width: Tokens.reduceTransparency ? 0 : 1
        border.color: Qt.rgba(0, 0, 0, Tokens.glassEdgeDarkenAlpha)
    }

    // Specular rim: 1 px white at the top edge, fading over glassSpecularFade px.
    Rectangle {
        visible: !Tokens.reduceTransparency
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
        height: Math.min(Tokens.glassSpecularFade, parent.height / 2)
        radius: Math.max(0, glass.radius - 1)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, Tokens.glassSpecularAlpha * (Tokens.dark ? 0.5 : 1)) }
            GradientStop { position: 0.06; color: Qt.rgba(1, 1, 1, 0.08) }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }
}
