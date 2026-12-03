import QtQuick
import ShelfKit

// Golden Gate Spotlight/Apps results panel (SPEC-spotlight-apps.md 1.3, 2.3): medium-tint glass over the blur
// shelf-glass draws for this rect (wallpaper stays visible, ~20-25 % darker), r36, 0.5pt darker rim.
Rectangle {
    radius: Tokens.spotlightPanelRadius
    color: Qt.rgba(Tokens.spotlightPanelTint[0] / 255, Tokens.spotlightPanelTint[1] / 255, Tokens.spotlightPanelTint[2] / 255,
                   Tokens.reduceTransparency ? Tokens.spotlightReducedPanelAlpha : Tokens.spotlightPanelTintAlpha)
    border.width: 1
    border.color: Qt.rgba(0, 0, 0, Tokens.spotlightPanelRimAlpha)
    Rectangle {   // faint top highlight just inside the rim
        anchors { fill: parent; margins: 1 }
        radius: parent.radius - 1
        color: "transparent"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, Tokens.spotlightPanelInnerRimAlpha)
    }
}
