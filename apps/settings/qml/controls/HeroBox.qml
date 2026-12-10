import QtQuick
import ShelfKit

// The centred intro box on top of hub panes (General): 48 pt pane icon, bold title, grey description.
Group {
    id: hero
    property string symbol
    property string tint: "grey"
    property string title
    property string description
    Column {
        width: parent.width
        topPadding: Tokens.settingsHeroTop
        bottomPadding: Tokens.settingsHeroBottom
        PaneIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            size: Tokens.settingsHeroIcon; symbol: hero.symbol; tint: hero.tint
        }
        Item { width: 1; height: Tokens.settingsHeroIconGap }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: hero.title; font: Tokens.title1StyleEmphasizedFont; color: Tokens.labelPrimary
        }
        Item { width: 1; height: Tokens.settingsHeroTextGap }
        Text {
            width: parent.width - 2 * Tokens.settingsContentMargin; anchors.horizontalCenter: parent.horizontalCenter
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            lineHeightMode: Text.FixedHeight; lineHeight: Tokens.settingsHeroLineHeight
            text: hero.description
            font: Tokens.bodyFont; color: Tokens.labelSecondary
        }
    }
}
