import QtQuick
import ShelfKit
import ShelfShell

// One notification as a Golden Gate glass card (IDEA.md 5.6): app icon, bold title, 2-line body, time;
// hover shows the close button and action buttons. Click = the "default" action.
// stackTop = the newest card of a collapsed Notification Center stack: a click expands the group (stackClicked) and
// the hover close button clears the whole group (stackCleared), like macOS.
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
    required property string replyPlaceholder
    required property string phone   // the phone it comes from, "" = this computer
    // Reply (the "inline-reply" action) opens a text field in the card; the surface gives it the keyboard meanwhile
    property bool replying: false
    onReplyingChanged: {
        if (isBanner) NotificationsModel.pauseTimeout(notificationId, replying || hovered || held)
        if (replying) replyField.forceActiveFocus()
    }
    function sendReply() {
        const text = replyField.text
        if (text.trim() === "") return
        replying = false
        replyField.text = ""
        if (!NotificationsModel.reply(notificationId, text)) return
        if (animatedClose) closeRequested()
        else NotificationsModel.dismiss(notificationId)
    }
    property bool isBanner: false
    property bool held: false   // a banner being swiped doesn't time out under the finger
    onHeldChanged: if (isBanner) NotificationsModel.pauseTimeout(notificationId, held || replying || hovered)
    property bool stackTop: false
    signal stackClicked()
    signal stackCleared()
    // Notification Center animates a cleared card out before it is dismissed: the close button then only asks
    property bool animatedClose: false
    signal closeRequested()
    function run(action) {   // default or a button's action
        if (!animatedClose) { NotificationsModel.invoke(notificationId, action); return }
        if (NotificationsModel.trigger(notificationId, action)) closeRequested()
    }
    // the text/icons only (a card gathering into a stack keeps its glass at the stack edge's tint)
    property real contentOpacity: 1
    readonly property bool mirrored: LayoutMirroring.enabled
    property real soft: 0   // 1..0: a banner's content sharpens while it slides in (motion.springs.$bannerSlide)
    // Settings > Notifications: "Show previews: Never" (or off for this app) shows only the app and "Notification"
    readonly property bool showPreview: preview && ShellSettings.notificationPreviews !== "never"
    readonly property bool isTile: true      // glass rect for the tiled surface
    readonly property bool hovered: hover.hovered
    width: Tokens.bannerWidth
    height: content.implicitHeight + 2 * Tokens.notificationCenterCardPaddingY

    // ref 09 @2x: ~22pt. Dark: macOS 27 dropped the dark tint, notifications use the menu glass (SPEC-dark.md 5)
    Capsule { anchors.fill: parent; radius: Tokens.notificationCenterCardRadius; tint: Tokens.dark ? Tokens.menuVeil : Tokens.glassTint }
    HoverHandler {
        id: hover
        onHoveredChanged: if (card.isBanner) NotificationsModel.pauseTimeout(card.notificationId, hovered || card.replying || card.held)
    }
    TapHandler {
        // TapHandlers only grab passively: a click on the close or an action button reaches this one too, and the
        // default action then removed the card at once (no close animation, the action ran twice)
        onTapped: (pt) => {
            for (const b of [closeButton, actionRow, replyBox]) {
                const q = b.mapFromItem(card, pt.position.x, pt.position.y)
                if (b.visible && q.x >= 0 && q.y >= 0 && q.x < b.width && q.y < b.height) return
            }
            if (card.stackTop) card.stackClicked()
            else card.run("default")
        }
    }

    Row {
        id: content
        x: card.mirrored ? 12 : Tokens.notificationCenterCardTextX; y: Tokens.notificationCenterCardPaddingY
        opacity: card.contentOpacity * (1 - card.soft)
        layer.enabled: card.soft > 0
        layer.mipmap: true
        layer.effect: SoftBlur { radius: card.soft * Tokens.centerPanelBlurRadius }
        width: parent.width - Tokens.notificationCenterCardTextX - 12
        spacing: 10
        Column {
            width: content.width - (thumb.visible ? thumb.width + 10 : 0)
            spacing: 1
            Item {
                id: heading
                width: parent.width; height: title.implicitHeight
                AppIcon {   // beside the middle of the words
                    // apps send an icon name, a path, their desktop id or nothing at all: the apps model finds the sender's icon
                    name: AppsModel.count >= 0 ? AppsModel.senderIcon(card.appIcon, card.appName) : ""
                    size: Tokens.notificationCenterCardIcon
                    readonly property real from: Tokens.notificationCenterCardIconCenter - Tokens.notificationCenterCardTextX - size / 2
                    x: card.mirrored ? heading.width - from - size : from
                    y: (heading.height + (words.visible ? words.height + 1 : 0) - size) / 2
                    Rectangle {   // from the phone
                        objectName: "phoneBadge"
                        visible: card.phone !== ""
                        anchors { right: parent.right; bottom: parent.bottom; margins: -Tokens.notificationCenterPhoneBadgeOut }
                        width: Tokens.notificationCenterPhoneBadge; height: width; radius: width / 2
                        color: Tokens.notificationCloseFill
                        border.width: 1; border.color: Tokens.separator
                        Accessible.role: Accessible.StaticText
                        Accessible.name: qsTr("From %1").arg(card.phone)
                        SFSymbol { anchors.centerIn: parent; name: "iphone"; pointSize: Tokens.notificationCenterPhoneGlyph; color: Tokens.labelPrimary }
                    }
                }
                Text {
                    id: title
                    anchors { left: parent.left; right: when.left; rightMargin: 8 }
                    horizontalAlignment: Text.AlignLeft
                    text: card.showPreview ? (card.summary || card.appName) : card.appName
                    textFormat: Text.PlainText   // only the body may hold markup
                    font: Tokens.notificationTitleFont
                    color: Tokens.labelPrimary
                    elide: Text.ElideRight
                }
                Text {
                    id: when
                    anchors { right: parent.right; baseline: title.baseline }
                    text: NotificationsModel.relativeTime(card.time)
                    font: Tokens.footnoteStyleFont
                    color: Tokens.glassSecondary
                }
            }
            Text {
                id: words
                width: parent.width
                visible: !card.showPreview || !!card.body
                text: card.showPreview ? card.body : qsTr("Notification")
                textFormat: Text.StyledText
                wrapMode: Text.Wrap
                horizontalAlignment: card.mirrored ? Text.AlignLeft : undefined   // under the title, whatever it is written in
                maximumLineCount: 2
                elide: Text.ElideRight
                font: Tokens.notificationBodyFont
                color: Tokens.labelPrimary
                onLinkActivated: (l) => Qt.openUrlExternally(l)
            }
            Row {
                id: actionRow
                visible: card.hovered && !card.stackTop && !card.replying && card.actions.length > 0
                spacing: 6
                topPadding: 6
                Repeater {
                    model: card.actions
                    Rectangle {
                        required property var modelData
                        // side by side in the card; long ones share its width
                        width: Math.min(lbl.implicitWidth + 20, (actionRow.parent.width - (card.actions.length - 1) * actionRow.spacing) / card.actions.length)
                        height: 24; radius: 12
                        color: Tokens.notificationActionFill
                        Text { id: lbl; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 16); elide: Text.ElideRight; text: parent.modelData.label; font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelPrimary }
                        TapHandler { onTapped: {
                            const key = parent.modelData.key
                            // later: the card's own TapHandler sees this tap too and must still find the action row
                            if (key === "inline-reply") Qt.callLater(() => card.replying = true)
                            else card.run(key)
                        } }
                    }
                }
            }
            Item {
                id: replyBox
                visible: card.replying
                width: parent.width; height: visible ? Tokens.notificationCenterReplyHeight + 6 : 0
                Rectangle {
                    y: 6
                    width: parent.width; height: Tokens.notificationCenterReplyHeight; radius: height / 2
                    color: Tokens.notificationActionFill
                    border.width: 1; border.color: Tokens.separator
                    TextInput {
                        id: replyField
                        objectName: "notificationReply"
                        anchors { left: parent.left; right: send.left; margins: 10; verticalCenter: parent.verticalCenter }
                        font: Tokens.bodyFont; color: Tokens.labelPrimary
                        selectionColor: Tokens.textHighlight; selectedTextColor: color
                        clip: true
                        Keys.onReturnPressed: card.sendReply()
                        Keys.onEnterPressed: card.sendReply()
                        Keys.onEscapePressed: card.replying = false
                        Text {
                            visible: !replyField.text && !replyField.preeditText
                            width: parent.width; elide: Text.ElideRight
                            text: card.replyPlaceholder || qsTr("Message")
                            font: replyField.font; color: Tokens.labelTertiary
                        }
                    }
                    Rectangle {
                        id: send
                        anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter }
                        width: parent.height - 6; height: width; radius: width / 2
                        color: replyField.text.trim() !== "" ? Tokens.accent : Tokens.notificationActionFill
                        SFSymbol { anchors.centerIn: parent; name: "arrow.up"; pointSize: 10
                                   color: replyField.text.trim() !== "" ? "white" : Tokens.labelTertiary }
                        TapHandler { onTapped: Qt.callLater(card.sendReply) }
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

    // close button, top-left on hover (macOS); on a collapsed stack it clears the whole group
    Rectangle {
        id: closeButton
        objectName: "notificationClose"
        visible: card.hovered && card.contentOpacity > 0.5
        x: card.mirrored ? card.width - width - Tokens.notificationCenterCloseOffset : Tokens.notificationCenterCloseOffset; y: Tokens.notificationCenterCloseOffset
        width: Tokens.notificationCenterCloseButton; height: width; radius: width / 2
        color: Tokens.notificationCloseFill
        border.width: 1
        border.color: Tokens.separator
        SFSymbol { anchors.centerIn: parent; name: "xmark"; pointSize: Tokens.notificationCenterCloseGlyph; color: Tokens.labelSecondary }
        TapHandler {
            onTapped: {
                if (card.stackTop) card.stackCleared()
                else if (card.animatedClose) card.closeRequested()
                else NotificationsModel.dismiss(card.notificationId)
            }
        }
    }
}
