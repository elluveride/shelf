import QtQuick
import ShelfKit

// Rounded push button ("Screen Saver…", "Details…").
Rectangle {
    id: b
    property string text
    signal clicked()
    implicitWidth: label.implicitWidth + 2 * Tokens.settingsButtonPadding
    implicitHeight: Tokens.settingsButtonHeight
    width: implicitWidth; height: implicitHeight
    radius: Tokens.controlRadius
    color: tap.pressed ? Qt.darker(Tokens.settingsControl, Tokens.settingsPressedDarken) : Tokens.settingsControl
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Keys.onSpacePressed: b.clicked()
    FocusRing { target: b; targetRadius: Tokens.controlRadius }
    Text {
        id: label
        anchors.centerIn: parent
        text: b.text
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    TapHandler { id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
