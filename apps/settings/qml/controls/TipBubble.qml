import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit

// Help tag (macOS tooltip): small rounded bubble under the pointer's item, after a short delay.
B.ToolTip {
    id: bubble
    delay: Tokens.settingsTipDelayMs
    padding: Tokens.settingsTipPadding
    // wrap at the max width: the popup sizes itself from contentWidth, not from the label's (unwrapped) implicit width
    contentWidth: Math.min(metrics.advanceWidth + 1, Tokens.settingsTipMaxWidth)
    TextMetrics { id: metrics; font: Tokens.subheadlineStyleFont; text: bubble.text }
    contentItem: Text {
        text: bubble.text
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
