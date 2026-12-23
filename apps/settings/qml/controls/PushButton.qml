import QtQuick
import ShelfKit

// Rounded push button ("Screen Saver…", "Details…").
Rectangle {
    id: b
    property string text
    property bool prominent: false   // the default button: accent fill
    signal clicked()
    implicitWidth: label.implicitWidth + 2 * Tokens.settingsButtonPadding
    implicitHeight: Tokens.settingsButtonHeight
    width: implicitWidth; height: implicitHeight
    radius: Tokens.controlRadius
    readonly property color fill: prominent ? Tokens.accent : Tokens.settingsControl
    color: tap.pressed ? Qt.darker(fill, Tokens.settingsPressedDarken) : fill
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Keys.onSpacePressed: b.clicked()
    FocusRing { target: b; targetRadius: Tokens.controlRadius }
    Text {
        id: label
        anchors.centerIn: parent
        text: b.text
        font: Tokens.bodyFont
        color: b.prominent ? "white" : Tokens.labelPrimary
    }
    TapHandler { id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
