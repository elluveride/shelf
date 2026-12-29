import QtQuick
import ShelfKit

// Rounded push button ("Screen Saver…", "Details…"); `primary` = a sheet's default button (accent fill).
Rectangle {
    id: b
    property string text
    property bool primary: false
    property bool destructive: false
    property bool capsule: false   // an alert's button
    readonly property bool lit: primary && Window.active   // the default button of a window behind others is an ordinary one
    readonly property color fill: lit ? Tokens.accent : Tokens.settingsControl
    signal clicked()
    implicitWidth: label.implicitWidth + 2 * Tokens.settingsButtonPadding
    implicitHeight: capsule ? Tokens.portalDialogButtonHeight : Tokens.settingsButtonHeight
    width: implicitWidth; height: implicitHeight
    radius: capsule ? height / 2 : Tokens.controlRadius
    color: tap.pressed ? Qt.darker(fill, Tokens.settingsPressedDarken) : fill
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Keys.onSpacePressed: b.clicked()
    FocusRing { target: b; targetRadius: b.radius }
    Text {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, b.width - Tokens.settingsButtonPadding)
        elide: Text.ElideRight
        text: b.text
        font: Tokens.bodyFont
        color: b.lit ? Tokens.settingsLabelOnAccent : b.destructive ? Tokens.portalDialogError : Tokens.labelPrimary
    }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
