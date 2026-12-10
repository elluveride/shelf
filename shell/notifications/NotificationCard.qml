import QtQuick
import ShelfKit
import ShelfShell

// One notification as a Golden Gate glass card (IDEA.md 5.6): app icon, bold title, 2-line body, time;
// hover shows the close button and action buttons. Click = the "default" action.
Item {
    id: card
    required property int notificationId
    required property int index
    required property string appName
    required property string appIcon
    required property string summary
    required property string body
    required property var actions
    required property url image
    required property date time
    required property bool banner
    required property bool preview
    property bool isBanner: false
    // Settings > Notifications: "Show previews: Never" (or off for this app) shows only the app and "Notification"
    readonly property bool showPreview: preview && ShellSettings.notificationPreviews !== "never"
    readonly property bool isTile: true      // glass rect for the tiled surface
    readonly property bool hovered: hover.hovered
    width: Tokens.bannerWidth
    height: content.implicitHeight + 24

    // ref 09 @2x: ~22pt. Dark: macOS 27 dropped the dark tint, notifications use the menu glass (SPEC-dark.md 5)
    Capsule { anchors.fill: parent; radius: 22; tint: Tokens.dark ? Tokens.menuVeil : Tokens.glassTint }
    HoverHandler {
        id: hover
        onHoveredChanged: if (card.isBanner) NotificationsModel.pauseTimeout(card.notificationId, hovered)
    }
    TapHandler { onTapped: NotificationsModel.invoke(card.notificationId, "default") }

    Row {
        id: content
        x: 12; y: 12
        width: parent.width - 24
        spacing: 10
        AppIcon {
            id: icon
            // apps send an icon name, a path, or (often) their desktop id; resolve ids through the apps model
            name: { const a = AppsModel.get(card.appIcon); return a.icon || card.appIcon || "jarvis" }
            size: 34
        }
        Column {
            width: content.width - icon.width - 10 - (thumb.visible ? thumb.width + 10 : 0)
            spacing: 1
            Item {
                width: parent.width; height: title.implicitHeight
                Text {
                    id: title
                    anchors { left: parent.left; right: when.left; rightMargin: 8 }
                    text: card.showPreview ? (card.summary || card.appName) : card.appName
                    font: Tokens.bodyStyleEmphasizedFont
                    color: Tokens.labelPrimary
                    elide: Text.ElideRight
                }
                Text {
                    id: when
                    anchors { right: parent.right; baseline: title.baseline }
                    text: NotificationsModel.relativeTime(card.time)
                    font: Tokens.footnoteStyleFont
                    color: Tokens.labelSecondary
                }
            }
            Text {
                width: parent.width
                visible: !card.showPreview || !!card.body
                text: card.showPreview ? card.body : qsTr("Notification")
                textFormat: Text.StyledText
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                onLinkActivated: (l) => Qt.openUrlExternally(l)
            }
            Row {
                visible: card.hovered && card.actions.length > 0
                spacing: 6
                topPadding: 6
                Repeater {
                    model: card.actions
                    Rectangle {
                        required property var modelData
                        width: lbl.implicitWidth + 20; height: 24; radius: 12
                        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.07)
                        Text { id: lbl; anchors.centerIn: parent; text: parent.modelData.label; font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelPrimary }
                        TapHandler { onTapped: NotificationsModel.invoke(card.notificationId, parent.modelData.key) }
                    }
                }
            }
        }
        Image {
            id: thumb
            visible: card.showPreview && card.image.toString() !== ""
            source: card.image
            width: 40; height: 40
            fillMode: Image.PreserveAspectCrop
            sourceSize: Qt.size(80, 80)
        }
    }

    // close button, top-left on hover (macOS)
    Rectangle {
        visible: card.hovered
        x: -6; y: -6
        width: 20; height: 20; radius: 10
        color: Tokens.dark ? Qt.rgba(0.25, 0.25, 0.27, 0.95) : Qt.rgba(0.96, 0.96, 0.96, 0.97)
        border.width: 1
        border.color: Tokens.separator
        SFSymbol { anchors.centerIn: parent; name: "xmark"; pointSize: 8; color: Tokens.labelSecondary }
        TapHandler { onTapped: NotificationsModel.dismiss(card.notificationId) }
    }
}
