import QtQuick
import QtQuick.Effects
import ShelfKit

// Discover hero (880 x 340 pt in the reference): the app's first screenshot full bleed under a scrim, eyebrow, title,
// subtitle, and an app lockup with its Get button at the bottom. Without a screenshot, the app's brand colour.
Item {
    id: card
    property var app: ({})
    signal openApp(string id)

    readonly property color brand: (Tokens.dark ? (app.brandDark || app.brand) : (app.brand || app.brandDark))
                                   || Tokens.appStoreHeroFallback

    Item {
        id: art
        anchors.fill: parent
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
        Rectangle {
            anchors.fill: parent
            color: card.brand
        }
        Image {
            id: shot
            anchors.fill: parent
            source: card.app.screenshot || ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize.width: width * 2
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity { MotionAnimation { duration: Tokens.appStoreFadeMs; curve: "easeInOut" } }
        }
        Rectangle {   // scrim behind the text (left to right)
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Tokens.appStoreHeroScrim }
                GradientStop { position: Tokens.appStoreHeroScrimEnd; color: "transparent" }
            }
        }
        Rectangle {   // and under the lockup
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            height: Tokens.appStoreHeroLockupScrim
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: Tokens.appStoreHeroScrim }
            }
        }
    }
    Rectangle {
        id: mask
        anchors.fill: parent
        radius: Tokens.appStoreHeroRadius
        visible: false
        layer.enabled: true
    }

    Column {
        x: Tokens.appStoreHeroTextInset
        y: Tokens.appStoreHeroTextTop
        width: Math.min(Tokens.appStoreHeroTextWidth, card.width - 2 * x)
        spacing: Tokens.appStoreHeroTitleGap
        Text {
            text: card.app.eyebrow || ""
            visible: text !== ""
            font: Tokens.appStoreEyebrowFont
            color: Tokens.appStoreHeroSubtext
        }
        Text {
            width: parent.width
            text: card.app.title || card.app.name || ""
            horizontalAlignment: Text.AlignLeft
            font: Tokens.appStoreHeroTitleFont
            color: Tokens.appStoreHeroText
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
            color: Tokens.appStoreHeroSubtext
            elide: Text.ElideRight
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: card.openApp(card.app.id)
    }

    // app lockup: icon, name, category, Get
    Item {
        x: Tokens.appStoreHeroTextInset
        width: card.width - 2 * x
        height: Tokens.appStoreHeroLockupIcon
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Tokens.appStoreHeroLockupBottom
        AppIconImage {
            id: icon
            appId: card.app.id || ""
            source: card.app.icon || ""
            size: Tokens.appStoreHeroLockupIcon
        }
        Column {
            anchors.left: icon.right
            anchors.leftMargin: Tokens.appStoreAppRowGap
            anchors.right: get.left
            anchors.rightMargin: Tokens.appStoreAppRowGap
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                text: card.app.name || ""
                horizontalAlignment: Text.AlignLeft
                font: Tokens.emphasizedFont
                color: Tokens.appStoreHeroText
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: card.app.category || ""
                font: Tokens.calloutStyleFont
                color: Tokens.appStoreHeroSubtext
                elide: Text.ElideRight
            }
        }
        GetButton {
            id: get
            onMedia: true
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            appId: card.app.id || ""
        }
    }
}
