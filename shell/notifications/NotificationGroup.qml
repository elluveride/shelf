import QtQuick
import ShelfKit
import ShelfShell

// One app's notifications in Notification Center (macOS 14+ stacks; Golden Gate ref 09). A single notification is a
// plain card. Two or more collapse into a stack: the newest card on top with the next one or two cards' lower edges
// peeking out below it (narrower each level). Clicking the stack expands the group: a header with the app name,
// "Show Less" and a clear button, then every card (each with its own hover close button). Expanded state lives in
// NotificationsModel (setGroupExpanded) so it survives the list being rebuilt.
//
// Motion (macOS): expanding springs the cards out from behind the top card (each one starts as its peeking edge) and
// the header fades in; Show Less gathers them back before the model collapses. Clearing slides the group (or one
// card) out to the right while its room closes, then removes it. The model rebuilds every delegate on each change,
// so motion that ends in a model change runs first and commits at the end (out/collapse), and motion that starts
// with one runs in the new delegate when the change is fresh (group.toggledAt). Reduce motion: instant.
Item {
    id: grp
    required property var group
    readonly property int count: group.count
    readonly property bool expanded: group.expanded === true
    readonly property var items: group.items || []
    readonly property real gap: Tokens.notificationCenterGroupGap
    width: Tokens.bannerWidth
    property bool overWindow: false   // text and buttons outside the cards need glass (NotificationCenter)
    readonly property bool mirrored: LayoutMirroring.enabled
    signal moved()   // geometry changed mid-animation: the Notification Center re-syncs its blur rects

    // 1 = laid out, 0 = gathered into the collapsed stack (expanded groups only)
    property real reveal: 1
    // 0..1 while the whole group is cleared: it slides out to the right and its room closes
    property real leave: 0
    // 0..1 while the header goes away because the second-last card of an expanded group is cleared
    property real headerOut: 0
    property real topHeight: 0          // the newest card's height (the stack's top card)
    readonly property real headerSpace: (Tokens.notificationCenterGroupHeaderHeight + gap) * reveal * (1 - headerOut)
    readonly property real collapsedHeight: topHeight + Tokens.notificationCenterStackPeek
                                            + (count > 2 ? Tokens.notificationCenterStackPeek2 : 0)
    readonly property real layoutHeight: !expanded && count > 1 ? stack.height
                                         : expanded ? collapsedHeight + (headerSpace + cards.height - collapsedHeight) * reveal
                                         : cards.height
    // The parent column adds its spacing after every item: a group that has left takes that spacing with it
    // (height -spacing), so nothing below jumps when the model finally drops it.
    property real columnSpacing: parent && parent.spacing !== undefined ? parent.spacing : 0
    height: leave > 0 ? (layoutHeight + columnSpacing) * (1 - leave) - columnSpacing : layoutHeight
    onRevealChanged: moved()
    onLeaveChanged: moved()
    onHeightChanged: moved()

    readonly property bool animate: !Tokens.reduceMotion
    Component.onCompleted: {
        // this delegate replaces one that was just collapsed/expanded by a click: spring out from the stack
        if (expanded && animate && Date.now() - (group.toggledAt || 0) < Tokens.springSettleDuration) {
            reveal = 0
            revealAnim.to = 1
            revealAnim.restart()
        }
    }
    MotionAnimation { id: revealAnim; target: grp; property: "reveal"; role: "panel"; curve: "spring"
                      property bool commitCollapse: false
                      onFinished: if (commitCollapse) NotificationsModel.setGroupExpanded(grp.group.key, false) }
    function collapse() {
        if (!animate) { NotificationsModel.setGroupExpanded(group.key, false); return }
        revealAnim.commitCollapse = true
        revealAnim.to = 0
        revealAnim.restart()
    }
    MotionAnimation { id: leaveAnim; target: grp; property: "leave"; to: 1; role: "notificationClear"; curve: "easeInOut"
                      property bool commit: true
                      onFinished: if (commit) NotificationsModel.clearGroup(grp.group.key) }
    // clear the whole group; commit = false when Clear All removes everything at the end itself
    function clearOut(commit) {
        if (!animate) { if (commit) NotificationsModel.clearGroup(group.key); return }
        leaveAnim.commit = commit
        leaveAnim.restart()
    }

    Item {
        id: body
        width: grp.width
        height: grp.layoutHeight
        opacity: 1 - grp.leave
        transform: Translate { x: (grp.mirrored ? -1 : 1) * grp.leave * (grp.width + Tokens.notificationCenterCloseButton) }

        // ---- expanded: header row
        Item {
            visible: grp.expanded && grp.reveal > 0
            opacity: grp.reveal * (1 - grp.headerOut)
            width: grp.width
            height: Tokens.notificationCenterGroupHeaderHeight
            HeaderText {
                onGlass: grp.overWindow
                anchors { left: parent.left; leftMargin: grp.overWindow ? Tokens.notificationCenterClearPadding : 2; right: headerButtons.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                text: grp.group.appName || ""
                elide: Text.ElideRight
                font.family: Tokens.title3StyleEmphasizedFont.family
                font.pixelSize: Tokens.title3StyleEmphasizedFont.pixelSize
                font.letterSpacing: Tokens.title3StyleEmphasizedFont.letterSpacing
            }
            Row {
                id: headerButtons
                anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
                spacing: 6
                layoutDirection: grp.mirrored ? Qt.LeftToRight : Qt.RightToLeft   // the clear button keeps its right edge while it widens
                ClearButton {
                    anchors.verticalCenter: parent.verticalCenter
                    isTile: grp.overWindow
                    onClicked: grp.clearOut(true)
                    onWidthChanged: grp.moved()
                }
                Rectangle {   // Show Less
                    readonly property bool isTile: grp.overWindow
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
                    TapHandler { onTapped: grp.collapse() }
                }
            }
        }

        // ---- expanded (or a single notification): every card
        Column {
            id: cards
            y: grp.expanded ? grp.headerSpace : 0
            width: grp.width
            spacing: grp.gap
            visible: grp.expanded || grp.count === 1
            Repeater {
                model: grp.expanded || grp.count === 1 ? grp.items : []
                Item {   // a card's slot: its room closes when the card is cleared
                    id: slot
                    required property var modelData
                    required property int index
                    property real leave: 0
                    width: grp.width
                    height: leave > 0 ? (card.height + grp.gap) * (1 - leave) - grp.gap : card.height
                    z: grp.count - index          // newer cards above older ones (they gather behind the top card)
                    onHeightChanged: if (index === 0) grp.topHeight = card.height
                    Component.onCompleted: if (index === 0) grp.topHeight = card.height
                    // where this card sits in the collapsed stack: the k-th peeking edge (bottom below the top card's
                    // by the peeks, inset on both sides); cards past the third hide behind the third
                    readonly property int level: Math.min(index, 2)
                    readonly property real peekBottom: level === 0 ? 0 : level === 1 ? Tokens.notificationCenterStackPeek
                                                       : Tokens.notificationCenterStackPeek + Tokens.notificationCenterStackPeek2
                    readonly property real inset: level === 0 ? 0 : level === 1 ? Tokens.notificationCenterStackInset
                                                  : Tokens.notificationCenterStackInset2
                    readonly property real edgeFade: index === 0 ? 1 : index === 1 ? Tokens.notificationCenterStackPeekOpacity
                                                     : index === 2 ? Tokens.notificationCenterStackPeek2Opacity : 0
                    readonly property real gatherDy: index === 0 ? 0 : grp.topHeight + peekBottom - card.height - y
                    NotificationCard {
                        id: card
                        notificationId: slot.modelData.notificationId
                        index: slot.index
                        appName: slot.modelData.appName
                        appIcon: slot.modelData.appIcon
                        summary: slot.modelData.summary
                        body: slot.modelData.body
                        actions: slot.modelData.actions
                        image: slot.modelData.image
                        time: slot.modelData.time
                        banner: false
                        preview: slot.modelData.preview
                        replyPlaceholder: slot.modelData.replyPlaceholder
                        phone: slot.modelData.phone
                        onHeightChanged: if (slot.index === 0) grp.topHeight = height
                        readonly property real g: grp.expanded ? 1 - grp.reveal : 0   // 1 = gathered
                        opacity: (1 - g + g * slot.edgeFade) * (1 - slot.leave)
                        // the text shows only once the card is mostly out from behind the (translucent) top card
                        contentOpacity: slot.index === 0 ? 1 : Math.max(0, 1 - 2 * g)
                        transform: [
                            Scale { origin.x: card.width / 2; xScale: 1 - card.g * 2 * slot.inset / card.width },
                            Translate { y: card.g * slot.gatherDy; x: (grp.mirrored ? -1 : 1) * slot.leave * (grp.width + Tokens.notificationCenterCloseButton) }
                        ]
                        animatedClose: grp.animate
                        onCloseRequested: {
                            if (grp.count === 1) { grp.clearOut(true); return }   // the group goes with its last card
                            if (grp.count === 2) headerOutAnim.restart()           // back to a single card: no header
                            slotLeave.restart()
                        }
                    }
                    MotionAnimation { id: slotLeave; target: slot; property: "leave"; to: 1; role: "notificationClear"; curve: "easeInOut"
                                      onFinished: NotificationsModel.dismiss(card.notificationId) }
                    onLeaveChanged: grp.moved()
                }
            }
        }
        MotionAnimation { id: headerOutAnim; target: grp; property: "headerOut"; to: 1; role: "notificationClear"; curve: "easeInOut" }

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
                replyPlaceholder: newest.replyPlaceholder || ""
                phone: newest.phone || ""
                onStackClicked: NotificationsModel.setGroupExpanded(grp.group.key, true)
                onStackCleared: grp.clearOut(true)
            }
            TapHandler {   // the peeking edges expand too
                onTapped: (pt) => { if (pt.position.y > top.height) NotificationsModel.setGroupExpanded(grp.group.key, true) }
            }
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
