import QtQuick
import ShelfKit

// Discover story card (430 x 230 pt in the reference): eyebrow, title, subtitle on the left, round art on the right
// (the app's icon on its brand colour).
Rectangle {
    id: card
    property var app: ({})
    signal openApp(string id)

    radius: Tokens.appStoreStoryRadius
    color: press.pressed ? Tokens.appStoreCardPressed : Tokens.appStoreCard

    MouseArea {
        id: press
        anchors.fill: parent
        onClicked: card.openApp(card.app.id)
    }
    Column {
        x: Tokens.appStoreStoryInset
        y: Tokens.appStoreStoryTextTop
        width: Math.max(0, circle.x - x - Tokens.appStoreAppRowGap)
        spacing: Tokens.appStoreHeroTitleGap
        Text {
            text: card.app.eyebrow || ""
            visible: text !== ""
            font: Tokens.appStoreEyebrowFont
            color: Tokens.labelSecondary
        }
        Text {
            width: parent.width
            text: card.app.title || card.app.name || ""
            horizontalAlignment: Text.AlignLeft
            font: Tokens.appStoreStoryTitleFont
            color: Tokens.labelPrimary
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Item { width: 1; height: Tokens.appStoreHeroSubtitleGap - Tokens.appStoreHeroTitleGap }
        Text {
            width: parent.width
            text: card.app.subtitle || card.app.summary || ""
            horizontalAlignment: Text.AlignLeft
            font: Tokens.bodyStyleFont
            color: Tokens.labelSecondary
            elide: Text.ElideRight
        }
    }
    Rectangle {
        id: circle
        width: Math.min(Tokens.appStoreStoryArt, card.height - 2 * Tokens.appStoreStoryArtRight)
        height: width
        radius: width / 2
        anchors.right: parent.right
        anchors.rightMargin: Tokens.appStoreStoryArtRight
        anchors.verticalCenter: parent.verticalCenter
        color: (Tokens.dark ? (card.app.brandDark || card.app.brand) : (card.app.brand || card.app.brandDark))
               || Tokens.appStoreStoryArtFallback
        AppIconImage {
            anchors.centerIn: parent
            appId: card.app.id || ""
            source: card.app.icon || ""
            size: circle.width * Tokens.appStoreStoryArtIconScale
        }
    }
}
