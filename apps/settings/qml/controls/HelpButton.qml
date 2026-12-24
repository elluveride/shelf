import QtQuick
import ShelfKit

// The round "?" button macOS puts at the bottom right of a pane. Shelf has no help book yet, so it is disabled
// unless the pane connects clicked().
Rectangle {
    id: help
    signal clicked()
    width: Tokens.settingsHelpButton; height: width; radius: width / 2
    color: tap.pressed ? Qt.darker(Tokens.settingsControl, Tokens.settingsPressedDarken) : Tokens.settingsControl
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Keys.onSpacePressed: help.clicked()
    FocusRing { target: help }
    Text {
        anchors.centerIn: parent
        text: "?"
        font: Tokens.emphasizedFont
        color: Tokens.labelPrimary
    }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; id: tap; enabled: help.enabled; onTapped: help.clicked() }
}
