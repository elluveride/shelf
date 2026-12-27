import QtQuick
import ShelfKit

// Golden Gate push button in panels (ref 27-Golden-Gate-TextEdit-Open.png: 24 pt capsules, #ECECEC fill, 78 pt
// minimum for Cancel/Open). The default button is accent-filled with white text once it can act.
Rectangle {
    id: b
    property string text
    property bool isDefault: false
    property bool destructive: false
    signal clicked()
    readonly property bool lit: isDefault && enabled && Window.active
    implicitWidth: Math.max(Tokens.filePanelButtonMinWidth, label.implicitWidth + 2 * Tokens.filePanelButtonPadding)
    implicitHeight: Tokens.filePanelControlHeight
    width: implicitWidth; height: implicitHeight
    radius: height / 2
    color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
               : (tap.pressed ? Tokens.filePanelControlPressed : Tokens.filePanelControl)
    activeFocusOnTab: enabled
    Keys.onSpacePressed: b.clicked()
    Rectangle {   // focus ring (Tab navigation)
        visible: b.activeFocus
        anchors.fill: parent
        anchors.margins: -Tokens.settingsFocusRing
        radius: height / 2
        color: "transparent"
        border.width: Tokens.settingsFocusRing
        border.color: Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, Tokens.settingsFocusRingAlpha)
    }
    Text {
        id: label
        anchors.centerIn: parent
        text: b.text
        font: Tokens.bodyFont
        color: b.lit ? "white" : b.enabled ? (b.destructive ? Tokens.portalDialogError : Tokens.filePanelControlText) : Tokens.filePanelControlTextDisabled
    }
    TapHandler { id: tap; enabled: b.enabled; onTapped: b.clicked() }
}
