import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfPhone

// Messages (27-Golden-Gate-Messages.png): the phone's conversations at the left, the open one at the right. Texts stay on the phone;
// this window only shows them while the phone is there.
Window {
    id: win
    objectName: "messagesWindow"
    width: Tokens.messagesWindowWidth; height: Tokens.messagesWindowHeight
    minimumWidth: Tokens.messagesMinWidth; minimumHeight: Tokens.messagesMinHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: Texts.thread.title || qsTr("Messages")
    Look {}

    property bool composing: false   // a new message: To: and no conversation yet
    property string query
    readonly property var rows: query === "" ? Texts.threads : Texts.threads.filter((t) => (t.title + " " + t.text + " " + t.address).toLowerCase().includes(query.toLowerCase()))
    readonly property string why: !Phone.on || !Phone.running || Phone.state.paired === false ? "setup" : Phone.state.connected !== true ? "away"
                                  : Phone.state.on && Phone.state.on.messages === false ? "off" : (Phone.state.can || []).includes("sms.read") ? "" : Phone.state.can && Phone.state.can.length ? "denied" : ""
    function compose() { composing = true; Texts.open(""); to.text = ""; to.forceActiveFocus() }
    function show(id) { composing = false; Texts.open(id); field.forceActiveFocus() }
    Connections { target: Texts; function onCurrentChanged() { if (Texts.current !== "") win.composing = false } }

    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    Shortcut { sequences: ["Meta+N", StandardKey.New]; onActivated: win.compose() }
    Shortcut { sequences: [StandardKey.Find, "Meta+F"]; onActivated: search.focusField() }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.messagesContent

        // ---------------------------------------------------------------- conversations
        Rectangle {
            id: sidebar
            width: Tokens.messagesSidebarWidth; height: parent.height
            topLeftRadius: Tokens.windowRadius; bottomLeftRadius: Tokens.windowRadius
            color: Tokens.messagesSidebar
            WindowDragArea { width: parent.width; height: Tokens.messagesSearchTop; window: win }
            TrafficLights {
                x: Tokens.settingsTrafficCenter - Tokens.trafficLightFirstCenterX
                y: Tokens.settingsTrafficCenter - Tokens.trafficLightDiameter / 2
                active: win.active
                onCloseClicked: win.close()
                onMinimizeClicked: win.showMinimized()
                onZoomClicked: win.visibility === Window.Maximized ? win.showNormal() : win.showMaximized()
            }
            RoundButton {
                objectName: "compose"
                anchors { right: parent.right; rightMargin: Tokens.messagesEdge; top: parent.top; topMargin: Tokens.messagesEdge }
                symbol: "square.and.pencil"; name: qsTr("New Message")
                enabled: Phone.able.includes("sms.send")
                onClicked: win.compose()
            }
            Rectangle {
                id: search
                function focusField() { searchInput.forceActiveFocus(); searchInput.selectAll() }
                x: Tokens.messagesEdge; y: Tokens.messagesSearchTop
                width: parent.width - 2 * x; height: Tokens.messagesFieldHeight; radius: height / 2
                color: Tokens.messagesField
                border { width: 1; color: searchInput.activeFocus ? Tokens.accent : Tokens.messagesFieldStroke }
                SFSymbol { id: lens; x: Tokens.messagesFieldPadX; anchors.verticalCenter: parent.verticalCenter; name: "magnifyingglass"; pointSize: Tokens.messagesCircleGlyph - 2; color: Tokens.labelSecondary }
                TextInput {
                    id: searchInput
                    objectName: "searchField"
                    anchors { left: lens.right; leftMargin: 6; right: parent.right; rightMargin: Tokens.messagesFieldPadX; verticalCenter: parent.verticalCenter }
                    font: Tokens.bodyFont; color: Tokens.labelPrimary
                    selectionColor: Tokens.textHighlight; selectedTextColor: color
                    clip: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Search")
                    onTextChanged: win.query = text.trim()
                    Keys.onEscapePressed: text = ""
                    Text { visible: searchInput.text === ""; text: qsTr("Search"); font: searchInput.font; color: Tokens.labelSecondary }
                }
            }
            ListView {
                id: list
                objectName: "conversations"
                Scroller { of: list }
                anchors { fill: parent; topMargin: Tokens.messagesListTop }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: win.rows.length
                currentIndex: -1
                onAtYEndChanged: if (atYEnd && Texts.more && win.query === "") Texts.loadMore()
                delegate: Item {
                    id: row
                    required property int index
                    readonly property var t: win.rows[index] || ({})
                    readonly property bool selected: !!t.id && t.id === Texts.current
                    readonly property bool blue: selected && win.active && activeFocus   // grey while somebody writes, as in the still
                    objectName: "conversation-" + t.id
                    width: list.width; height: Tokens.messagesRowHeight
                    Accessible.role: Accessible.ListItem
                    Accessible.name: [t.title, t.unread ? qsTr("%1 unread").arg(t.unread) : "", t.text, t.time].filter((x) => !!x).join(", ")
                    Accessible.onPressAction: win.show(t.id)
                    activeFocusOnTab: true
                    Keys.onSpacePressed: win.show(t.id)
                    Keys.onReturnPressed: win.show(t.id)
                    Rectangle {
                        id: plate
                        x: Tokens.messagesRowInset; width: parent.width - 2 * x; height: parent.height
                        radius: Tokens.messagesRowRadius
                        color: !row.selected ? "transparent" : row.blue ? Tokens.accent : Tokens.messagesRow
                    }
                    FocusRing { target: row; anchors.fill: plate; targetRadius: plate.radius }
                    readonly property color ink: blue ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
                    readonly property color ink2: blue ? Tokens.settingsLabelOnAccent : Tokens.labelSecondary
                    Rectangle {
                        visible: !!row.t.unread
                        x: Tokens.messagesRowInset + Tokens.messagesUnreadX; anchors.verticalCenter: parent.verticalCenter
                        width: Tokens.messagesUnreadDot; height: width; radius: width / 2
                        color: row.blue ? Tokens.settingsLabelOnAccent : Tokens.messagesUnread
                    }
                    Avatar {
                        id: face
                        x: Tokens.messagesRowInset + 2 * Tokens.messagesUnreadX + Tokens.messagesUnreadDot; anchors.verticalCenter: parent.verticalCenter
                        initials: row.t.initials || ""; group: !!row.t.group
                    }
                    Column {
                        anchors { left: face.right; leftMargin: Tokens.messagesRowInset; right: plate.right; rightMargin: Tokens.messagesRowInset; verticalCenter: parent.verticalCenter }
                        spacing: 1
                        Item {
                            width: parent.width; height: name.height
                            Text {
                                id: name
                                anchors { left: parent.left; right: time.left; rightMargin: 6 }
                                text: row.t.title || ""; textFormat: Text.PlainText; elide: Text.ElideRight; horizontalAlignment: Text.AlignLeft
                                font: Tokens.emphasizedFont; color: row.ink
                            }
                            Text { id: time; anchors { right: parent.right; baseline: name.baseline } text: row.t.time || ""; font: Tokens.subheadlineStyleFont; color: row.ink2 }
                        }
                        Text {
                            width: parent.width
                            text: row.t.text || (row.t.group ? qsTr("Group message") : qsTr("Attachment"))
                            textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; horizontalAlignment: Text.AlignLeft
                            font: Tokens.subheadlineStyleFont; color: row.ink2
                        }
                    }
                    MouseArea { anchors.fill: parent; onClicked: win.show(row.t.id) }
                }
                footer: Item {
                    width: list.width; height: note.visible ? note.implicitHeight + 2 * Tokens.messagesRowInset : 0
                    Text {
                        id: note
                        objectName: "rcsNote"
                        Accessible.role: Accessible.StaticText; Accessible.name: text
                        visible: win.why === "" && win.query === "" && win.rows.length > 0
                        x: Tokens.messagesContentMargin; y: Tokens.messagesRowInset
                        width: parent.width - 2 * x
                        wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Chats over RCS aren't in this list: Android hides them from other apps. New ones still come as notifications.")
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
            }
            Text {
                visible: win.query !== "" && win.rows.length === 0
                anchors { left: parent.left; right: parent.right; margins: Tokens.messagesContentMargin; top: parent.top; topMargin: Tokens.messagesListTop + Tokens.messagesContentMargin }
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                text: qsTr("No conversation here matches “%1”. Older texts can be searched on the phone.").arg(win.query)
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
            }
        }

        // ---------------------------------------------------------------- the open one
        Item {
            id: content
            x: sidebar.width; width: parent.width - x; height: parent.height

            Item {   // nothing to show, and what to do about it
                objectName: "emptyPage"
                visible: win.why !== "" || (!win.composing && Texts.current === "")
                anchors.fill: parent
                WindowDragArea { width: parent.width; height: Tokens.messagesHeaderHeight; window: win }
                Hero {
                    anchors { left: parent.left; right: parent.right; margins: 3 * Tokens.messagesContentMargin; verticalCenter: parent.verticalCenter }
                    width: undefined
                    icon: "messages"
                    title: win.why === "setup" ? qsTr("Messages Come From Your Phone") : win.why === "away" ? qsTr("Your Phone Isn't Connected") : win.why === "off" ? qsTr("Messages Is Switched Off")
                           : win.why === "denied" ? qsTr("The Phone Doesn't Share Its Texts") : Texts.threads.length ? qsTr("No Conversation Selected") : Texts.loading ? qsTr("Loading…") : qsTr("No Messages")
                    text: win.why === "setup" ? qsTr("Connect your phone in the app Phone. Its texts then appear here, and stay on it.")
                          : win.why === "away" ? qsTr("Texts are only kept on the phone. They come back as soon as it is in the same network.")
                          : win.why === "off" ? qsTr("Switch it on in the app Phone.") : win.why === "denied" ? qsTr("Allow it in the app Shelf on the phone.") : ""
                }
                PushButton {
                    visible: win.why === "setup" || win.why === "off"
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 3 * Tokens.messagesContentMargin }
                    capsule: true; primary: true
                    text: qsTr("Open Phone")
                    Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                    onClicked: Phone.openPhone()
                }
            }

            Item {
                id: header
                visible: win.why === "" && (win.composing || Texts.current !== "")
                width: parent.width; height: Tokens.messagesHeaderHeight
                z: 1
                Rectangle { anchors.fill: parent; topRightRadius: Tokens.windowRadius; color: Tokens.messagesContent }
                WindowDragArea { anchors.fill: parent; window: win }
                Column {
                    visible: !win.composing
                    anchors.centerIn: parent
                    spacing: 2
                    Avatar { anchors.horizontalCenter: parent.horizontalCenter; size: Tokens.messagesAvatarLarge; initials: Texts.thread.initials || ""; group: !!Texts.thread.group }
                    Text {
                        objectName: "conversationTitle"
                        Accessible.role: Accessible.Heading; Accessible.name: text
                        width: Math.min(implicitWidth, header.width - 4 * Tokens.messagesContentMargin)
                        text: Texts.thread.title || ""; textFormat: Text.PlainText; elide: Text.ElideRight
                        font: Tokens.subheadlineStyleEmphasizedFont; color: Tokens.labelPrimary
                    }
                }
                Rectangle {
                    visible: win.composing
                    x: Tokens.messagesEdge; y: Tokens.messagesEdge
                    width: parent.width - 2 * x; height: Tokens.messagesFieldHeight; radius: height / 2
                    color: Tokens.messagesField
                    border { width: 1; color: to.activeFocus ? Tokens.accent : Tokens.messagesFieldStroke }
                    Text { id: toLabel; x: Tokens.messagesFieldPadX; anchors.verticalCenter: parent.verticalCenter; text: qsTr("To:"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
                    TextInput {
                        id: to
                        objectName: "toField"
                        anchors { left: toLabel.right; leftMargin: 6; right: parent.right; rightMargin: Tokens.messagesFieldPadX; verticalCenter: parent.verticalCenter }
                        font: Tokens.bodyFont; color: text === "" || Texts.isNumber(text) ? Tokens.labelPrimary : Tokens.portalDialogError
                        selectionColor: Tokens.textHighlight; selectedTextColor: color
                        clip: true
                        maximumLength: 40
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("To: a phone number")
                        KeyNavigation.tab: field
                        Keys.onReturnPressed: field.forceActiveFocus()
                        Text { visible: to.text === ""; text: qsTr("Phone number"); font: to.font; color: Tokens.labelTertiary }
                    }
                }
            }

            ListView {
                id: talk
                objectName: "transcript"
                visible: header.visible
                Scroller { of: talk }
                anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: composer.top }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                topMargin: Tokens.messagesEdge; bottomMargin: Tokens.messagesEdge
                model: Texts.messages.length
                // stays at the newest one, unless somebody reads further up; older ones come in above without a jump
                property bool follows: true
                property int had: 0
                property string first
                onMovementEnded: follows = atYEnd
                onContentYChanged: { if (moving) follows = atYEnd; if (visible && Texts.older && contentY < originY + height / 2) Texts.loadOlder() }
                onContentHeightChanged: if (follows) Qt.callLater(positionViewAtEnd)
                onHeightChanged: if (follows) Qt.callLater(positionViewAtEnd)
                Connections {
                    target: Texts
                    function onCurrentChanged() { if (talk.first !== Texts.current) { talk.first = Texts.current; talk.follows = true; Qt.callLater(talk.positionViewAtEnd) } }
                    function onMessagesChanged() {
                        const more = Texts.messages.length - talk.had
                        talk.had = Texts.messages.length
                        if (talk.follows) Qt.callLater(talk.positionViewAtEnd)
                        else if (more > 1) Qt.callLater(() => talk.positionViewAtIndex(more, ListView.Beginning))
                    }
                }
                delegate: Bubble { required property int index; width: talk.width; message: Texts.messages[index] || ({}); group: !!Texts.thread.group }
            }

            // ------------------------------------------------------------ writing
            Item {
                id: composer
                visible: header.visible
                readonly property bool can: Phone.able.includes("sms.send") && (win.composing || !!Texts.thread.address)
                readonly property int parts: Texts.parts(field.text)
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: (can ? box.height : cannot.implicitHeight) + 2 * Tokens.messagesBottomInset + (count.visible ? count.height + 4 : 0)
                function send() {
                    if (!can || field.text.trim() === "") return
                    if (win.composing) { if (!Texts.begin(to.text, field.text)) { to.forceActiveFocus(); return } }
                    else Texts.send(field.text)
                    talk.follows = true
                    field.text = ""
                }
                Text {
                    id: cannot
                    objectName: "cannotSend"
                    Accessible.role: Accessible.StaticText; Accessible.name: text
                    visible: !composer.can
                    anchors { left: parent.left; right: parent.right; margins: Tokens.messagesContentMargin; verticalCenter: parent.verticalCenter }
                    horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    text: Texts.thread.group ? qsTr("Android lets only its own messages app answer a group. Please answer on the phone.") : qsTr("Sending texts isn't allowed on the phone yet. Allow it there in the app Shelf.")
                    font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                }
                Text {
                    id: count
                    visible: composer.can && composer.parts > 1
                    anchors { right: box.right; bottom: box.top; bottomMargin: 4 }
                    text: qsTr("Sent as %1 texts").arg(composer.parts)
                    font: Tokens.footnoteStyleFont; color: Tokens.labelSecondary
                }
                Rectangle {
                    id: box
                    visible: composer.can
                    anchors { left: parent.left; leftMargin: Tokens.messagesBottomInset; right: sendButton.left; rightMargin: Tokens.messagesEdge; bottom: parent.bottom; bottomMargin: Tokens.messagesBottomInset }
                    height: Math.max(Tokens.messagesCircle, Math.min(Tokens.messagesFieldMaxHeight, field.contentHeight + 2 * Tokens.messagesBubblePadY))
                    radius: Tokens.messagesCircle / 2
                    color: Tokens.messagesField
                    border { width: 1; color: field.activeFocus ? Tokens.accent : Tokens.messagesFieldStroke }
                    Flickable {
                        id: flick
                        Scroller { of: flick }
                        anchors { fill: parent; leftMargin: Tokens.messagesFieldPadX; rightMargin: Tokens.messagesFieldPadX; topMargin: Tokens.messagesBubblePadY; bottomMargin: Tokens.messagesBubblePadY }
                        contentHeight: field.contentHeight
                        interactive: contentHeight > height
                        clip: true
                        function follow(r) { if (r.y < contentY) contentY = r.y; else if (r.y + r.height > contentY + height) contentY = r.y + r.height - height }
                        TextEdit {
                            id: field
                            objectName: "messageField"
                            width: flick.width
                            wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText
                            font: Tokens.bodyStyleFont; color: Tokens.labelPrimary
                            selectionColor: Tokens.textHighlight; selectedTextColor: color
                            selectByMouse: true
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Text Message")
                            onCursorRectangleChanged: flick.follow(cursorRectangle)
                            onTextChanged: if (length > 1600) remove(1600, length)
                            Keys.onPressed: (e) => {
                                if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && !(e.modifiers & (Qt.ShiftModifier | Qt.AltModifier))) { composer.send(); e.accepted = true }
                                else if (e.key === Qt.Key_Tab || e.key === Qt.Key_Backtab) { const n = field.nextItemInFocusChain(e.key === Qt.Key_Tab); if (n) n.forceActiveFocus(Qt.TabFocusReason); e.accepted = true }
                            }
                            Text { visible: field.text === "" && !field.preeditText; text: qsTr("Text Message"); font: field.font; color: Tokens.labelTertiary }
                        }
                    }
                }
                RoundButton {
                    id: sendButton
                    objectName: "sendButton"
                    visible: composer.can
                    anchors { right: parent.right; rightMargin: Tokens.messagesBottomInset; bottom: parent.bottom; bottomMargin: Tokens.messagesBottomInset }
                    symbol: "arrow.up"; name: qsTr("Send"); filled: enabled
                    enabled: field.text.trim() !== "" && (!win.composing || Texts.isNumber(to.text))
                    onClicked: composer.send()
                }
            }
        }
    }
}
