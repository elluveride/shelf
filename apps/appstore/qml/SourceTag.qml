import QtQuick
import ShelfKit

// Where an app comes from (Flathub, Arch, AUR), beside its name in lists that have more than one source.
Rectangle {
    id: tag
    property string text
    visible: text !== ""
    width: visible ? label.implicitWidth + 2 * Tokens.appStoreTagPadding : 0
    height: Tokens.appStoreTagHeight
    radius: Tokens.appStoreTagRadius
    color: Tokens.appStoreGetButton
    Text {
        id: label
        anchors.centerIn: parent
        text: tag.text
        textFormat: Text.PlainText
        font: Tokens.caption2StyleEmphasizedFont
        color: Tokens.labelSecondary
    }
}
