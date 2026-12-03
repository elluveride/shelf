import QtQuick
import ShelfKit

// Edit-mode Remove button (ref 15): a light grey disc with a dark minus, centred badgeInset inside the corner.
Rectangle {
    id: badge
    signal clicked()
    width: Tokens.widgetsBadge; height: width; radius: width / 2
    x: Tokens.widgetsBadgeInset - width / 2
    y: Tokens.widgetsBadgeInset - height / 2
    color: Tokens.widgetBadge
    border.width: 0.5
    border.color: Tokens.widgetBadgeRim
    scale: tap.pressed ? 0.9 : 1
    Rectangle {
        anchors.centerIn: parent
        width: Tokens.widgetsMinusWidth; height: Tokens.widgetsMinusHeight; radius: height / 2
        color: Tokens.widgetBadgeInk
    }
    TapHandler { id: tap; onTapped: badge.clicked() }
}
