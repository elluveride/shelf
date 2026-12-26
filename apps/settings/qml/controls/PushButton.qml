import QtQuick
import ShelfKit

// Rounded push button ("Screen Saver…", "Details…"); `primary` = a sheet's default button (accent fill).
Rectangle {
    id: b
    property string text
    property bool primary: false
    property bool destructive: false
    property bool capsule: false   // an alert's button
    readonly property color fill: primary ? Tokens.accent : Tokens.settingsControl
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
        text: b.text
        font: Tokens.bodyFont
        color: b.primary ? Tokens.settingsLabelOnAccent : b.destructive ? Tokens.portalDialogError : Tokens.labelPrimary
    }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
