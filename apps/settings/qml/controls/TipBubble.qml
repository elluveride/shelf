import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit

// Help tag (macOS tooltip): small rounded bubble under the pointer's item, after a short delay.
B.ToolTip {
    id: bubble
    delay: Tokens.settingsTipDelayMs
    padding: Tokens.settingsTipPadding
    contentItem: Text {
        text: bubble.text
        width: Math.min(implicitWidth, Tokens.settingsTipMaxWidth)
        wrapMode: Text.WordWrap
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelPrimary
    }
    background: Rectangle {
        radius: Tokens.settingsTipRadius
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
    }
}
