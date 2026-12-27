import QtQuick
import ShelfKit

// Setup Assistant push button: capsule, accent-filled when primary (Continue), grey otherwise (Back).
Rectangle {
    id: b
    property string text
    property bool primary: false
    signal clicked()
    implicitWidth: Math.max(Tokens.setupAssistantButtonMinWidth, label.implicitWidth + 2 * Tokens.setupAssistantPadding / 2.5)
    implicitHeight: Tokens.setupAssistantButtonHeight
    width: implicitWidth; height: implicitHeight
    radius: Tokens.setupAssistantButtonRadius
    readonly property bool lit: primary && Window.active
    color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, 1.12) : Tokens.accent)
                   : (tap.pressed ? Qt.darker(Tokens.settingsControl, 1.08) : Tokens.settingsControl)
    opacity: enabled ? 1 : 0.45
    Text {
        id: label
        anchors.centerIn: parent
        text: b.text
        font: b.primary ? Tokens.emphasizedFont : Tokens.bodyFont
        color: b.lit ? "white" : Tokens.labelPrimary
    }
    TapHandler { id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
