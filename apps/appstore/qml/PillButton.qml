import QtQuick
import ShelfKit

// A capsule button of the store's sheets. `lit`: the chosen or default one.
Rectangle {
    id: button
    property string text
    property bool lit: false
    property bool large: false
    signal clicked()
    width: Math.max(large ? Tokens.appStoreReviewButtonWidth : 0, label.implicitWidth + height)
    height: large ? Tokens.portalDialogButtonHeight : Tokens.appStoreGetHeight
    radius: height / 2
    opacity: enabled ? 1 : Tokens.appStoreDisabledOpacity
    color: lit ? Tokens.accent : tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: if (enabled) clicked()
    Text {
        id: label
        anchors.centerIn: parent
        text: button.text
        textFormat: Text.PlainText
        font: Tokens.bodyFont
        color: button.lit ? "white" : Tokens.labelPrimary
    }
    MouseArea { id: tap; anchors.fill: parent; onClicked: button.clicked() }     // (a TapHandler loses the press to the Sheet's own)
}
