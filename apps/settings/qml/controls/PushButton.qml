import QtQuick
import ShelfKit

// Rounded push button ("Screen Saver…", "Details…").
Rectangle {
    id: b
    property string text
    signal clicked()
    implicitWidth: label.implicitWidth + 24
    implicitHeight: Tokens.settingsButtonHeight
    width: implicitWidth; height: implicitHeight
    radius: Tokens.controlRadius
    color: tap.pressed ? Qt.darker(Tokens.settingsControl, 1.08) : Tokens.settingsControl
    opacity: enabled ? 1 : 0.45
    Text {
        id: label
        anchors.centerIn: parent
        text: b.text
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    TapHandler { id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
