import QtQuick
import ShelfKit
import ShelfShell

// One app's notifications in Notification Center (macOS 14+ stacks; Golden Gate ref 09). A single notification is a
// plain card. Two or more collapse into a stack: the newest card on top with the next one or two cards' lower edges
// peeking out below it (narrower each level). Clicking the stack expands the group: a header with the app name,
// "Show Less" and a clear button, then every card (each with its own hover close button). Expanded state lives in
// NotificationsModel (setGroupExpanded) so it survives the list being rebuilt.
Column {
    id: grp
    required property var group   // NotificationsModel.groups entry
    readonly property int count: group.count
    readonly property bool expanded: group.expanded === true
    readonly property var items: group.items || []
    width: Tokens.bannerWidth
    spacing: Tokens.notificationCenterGroupGap

    // ---- expanded: header row
    Item {
        visible: grp.expanded
        width: grp.width
        height: Tokens.notificationCenterGroupHeaderHeight
        Text {
            anchors { left: parent.left; leftMargin: 2; right: headerButtons.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: grp.group.appName || ""
            elide: Text.ElideRight
            font.family: Tokens.title3StyleEmphasizedFont.family
            font.pixelSize: Tokens.title3StyleEmphasizedFont.pixelSize
            font.letterSpacing: Tokens.title3StyleEmphasizedFont.letterSpacing
            font.weight: Font.DemiBold
            color: Tokens.notificationHeaderInk
            style: Text.Raised; styleColor: Tokens.notificationHeaderShadow
        }
        Row {
            id: headerButtons
            anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
            spacing: 6
            layoutDirection: Qt.RightToLeft   // the clear button keeps its right edge while it widens
            ClearButton {
                anchors.verticalCenter: parent.verticalCenter
                onClicked: NotificationsModel.clearGroup(grp.group.key)
            }
            Rectangle {   // Show Less
                objectName: "showLess"
                anchors.verticalCenter: parent.verticalCenter
                height: Tokens.notificationCenterClearButton
                width: lessLabel.implicitWidth + 2 * Tokens.notificationCenterShowLessPadding
                radius: height / 2
                color: lessHover.hovered ? Tokens.notificationClearFillHover : Tokens.notificationClearFill
                Text {
                    id: lessLabel
                    anchors.centerIn: parent
                    text: qsTr("Show Less")
                    font: Tokens.subheadlineStyleEmphasizedFont
                    color: Tokens.notificationClearInk
                }
                HoverHandler { id: lessHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: NotificationsModel.setGroupExpanded(grp.group.key, false) }
            }
        }
    }

    // ---- expanded (or a single notification): every card
    Repeater {
        model: grp.expanded || grp.count === 1 ? grp.items : []
        NotificationCard {
            required property var modelData
            notificationId: modelData.notificationId
            appName: modelData.appName
            appIcon: modelData.appIcon
            summary: modelData.summary
            body: modelData.body
            actions: modelData.actions
            image: modelData.image
            time: modelData.time
            banner: false
            preview: modelData.preview
        }
    }

    // ---- collapsed stack: newest card + peeking edges
    Item {
        id: stack
        objectName: "notificationStack"
        visible: !grp.expanded && grp.count > 1
        width: grp.width
        height: visible ? top.height + Tokens.notificationCenterStackPeek + (grp.count > 2 ? Tokens.notificationCenterStackPeek2 : 0) : 0

        StackEdge {   // the third card's edge, lowest and narrowest
            visible: grp.count > 2
            inset: Tokens.notificationCenterStackInset2
            bottomY: top.height + Tokens.notificationCenterStackPeek + Tokens.notificationCenterStackPeek2
            strip: Tokens.notificationCenterStackPeek2
            fade: Tokens.notificationCenterStackPeek2Opacity
        }
        StackEdge {   // the second card's edge
            inset: Tokens.notificationCenterStackInset
            bottomY: top.height + Tokens.notificationCenterStackPeek
            strip: Tokens.notificationCenterStackPeek
            fade: Tokens.notificationCenterStackPeekOpacity
        }
        NotificationCard {
            id: top
            readonly property var newest: grp.items.length ? grp.items[0] : ({})
            index: 0
            stackTop: true
            notificationId: newest.notificationId || 0
            appName: newest.appName || ""
            appIcon: newest.appIcon || ""
            summary: newest.summary || ""
            body: newest.body || ""
            actions: newest.actions || []
            image: newest.image || ""
            time: newest.time || new Date()
            banner: false
            preview: newest.preview !== false
            onStackClicked: NotificationsModel.setGroupExpanded(grp.group.key, true)
            onStackCleared: NotificationsModel.clearGroup(grp.group.key)
        }
        TapHandler {   // the peeking edges expand too
            onTapped: (pt) => { if (pt.position.y > top.height) NotificationsModel.setGroupExpanded(grp.group.key, true) }
        }
    }

    // One peeking card edge: a glass tile (for the blur region) sized like a card's rounded bottom so its corners
    // match a real card's, mostly hidden behind the card above; only its lowest `strip` points are drawn.
    component StackEdge: Item {
        id: edge
        readonly property bool isTile: true
        property real inset
        property real bottomY
        property real strip
        property real fade: 1
        x: inset
        width: parent.width - 2 * inset   // (inline components don't see the outer ids)
        height: 2 * Tokens.notificationCenterCardRadius + strip
        y: bottomY - height
        Item {
            y: edge.height - edge.strip
            width: edge.width; height: edge.strip
            clip: true
            Capsule {
                y: -(edge.height - edge.strip)
                width: edge.width; height: edge.height
                radius: Tokens.notificationCenterCardRadius
                tint: Tokens.dark ? Tokens.menuVeil : Tokens.glassTint
                opacity: edge.fade
            }
        }
    }
}
