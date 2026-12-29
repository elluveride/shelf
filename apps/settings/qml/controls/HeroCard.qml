import QtQuick
import ShelfKit

// Pane intro card (Golden Gate Accessibility / Spotlight / Privacy): pane icon, title and a short description.
Group {
    id: hero
    property string symbol
    property string tint: "blue"
    property string title
    property string text
    Item {
        width: parent.width
        height: Math.max(icon.height, texts.height) + 2 * Tokens.settingsHeroCardPadding
        PaneIcon {
            id: icon
            x: Tokens.settingsGroupPadding; y: Tokens.settingsHeroCardPadding
            size: Tokens.settingsHeroCardIcon; symbol: hero.symbol; tint: hero.tint
        }
        Column {
            id: texts
            x: icon.x + icon.width + Tokens.settingsGroupPadding
            y: Tokens.settingsHeroCardPadding - 2
            width: parent.width - x - Tokens.settingsGroupPadding
            spacing: 1
            Text { width: parent.width; elide: Text.ElideRight; horizontalAlignment: Text.AlignLeft; text: hero.title; font: Tokens.bodyFont; color: Tokens.labelPrimary }
            Text {
                width: parent.width
                text: hero.text
                font: Tokens.subheadlineStyleFont
                color: Tokens.labelSecondary
                wrapMode: Text.WordWrap
            }
        }
    }
}
