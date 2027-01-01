import QtQuick
import ShelfKit
import ShelfPhone

// One message: the time after an hour of silence, who wrote it in a group, the bubble, and what went wrong
Item {
    id: b
    property var message: ({})
    property bool group: false
    readonly property bool out: !!message.out
    height: day.height + who.height + bubble.height + state.height + (message.tail ? Tokens.messagesBubbleGroupGap : Tokens.messagesBubbleGap)
    Accessible.role: Accessible.StaticText
    Accessible.name: [message.day, out ? qsTr("You") : message.from || "", words.text, message.why].filter((x) => !!x).join(", ")
    Text {
        id: day
        width: parent.width; height: text ? Math.ceil(1.3 * font.pixelSize) + 2 * Tokens.messagesBubbleGroupGap : 0
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        text: b.message.day || ""
        font: Tokens.footnoteStyleFont; color: Tokens.labelSecondary
    }
    Text {
        id: who
        x: Tokens.messagesContentMargin + Tokens.messagesBubblePadX; y: day.height
        height: text ? Math.ceil(1.3 * font.pixelSize) + 2 : 0
        text: b.group && !b.out ? b.message.from || "" : ""; textFormat: Text.PlainText
        font: Tokens.footnoteStyleFont; color: Tokens.labelSecondary
    }
    Rectangle {
        id: bubble
        objectName: b.out ? "sentBubble" : "receivedBubble"
        readonly property real most: b.width * Tokens.messagesBubbleMaxRatio - 2 * Tokens.messagesBubblePadX
        y: day.height + who.height
        x: b.out ? b.width - width - Tokens.messagesContentMargin : Tokens.messagesContentMargin
        width: words.width + 2 * Tokens.messagesBubblePadX
        height: words.contentHeight + 2 * Tokens.messagesBubblePadY
        radius: Tokens.messagesBubbleRadius
        // the last of a row has its corner drawn in, towards the one who wrote it
        bottomRightRadius: b.out && b.message.tail ? radius / 4 : radius
        bottomLeftRadius: !b.out && b.message.tail ? radius / 4 : radius
        color: b.out ? (Tokens.increaseContrast ? Tokens.messagesSentContrast : Tokens.messagesSent) : Tokens.messagesReceived
        opacity: b.message.state === "sending" ? 0.6 : 1
        TextEdit {
            id: words
            x: Tokens.messagesBubblePadX; y: Tokens.messagesBubblePadY
            width: Math.min(bubble.most, Math.ceil(measure.implicitWidth))
            readOnly: true; selectByMouse: true; activeFocusOnPress: false
            textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap
            text: (b.message.text || "") + (b.message.extras ? (b.message.text ? "\n" : "") + (b.message.extras === 1 ? qsTr("1 attachment, on the phone") : qsTr("%1 attachments, on the phone").arg(b.message.extras)) : "")
            font: Tokens.bodyStyleFont
            color: b.out ? "white" : Tokens.labelPrimary
            selectionColor: Tokens.textHighlight; selectedTextColor: Tokens.labelPrimary
        }
        Text { id: measure; visible: false; text: words.text; textFormat: Text.PlainText; font: words.font }
    }
    Row {
        id: state
        y: bubble.y + bubble.height
        x: b.width - width - Tokens.messagesContentMargin
        height: visible ? implicitHeight + 4 : 0
        visible: b.message.state === "failed"
        spacing: 6
        Text { text: b.message.why || ""; font: Tokens.footnoteStyleFont; color: Tokens.portalDialogError }
        Repeater {
            model: b.message.id && b.message.id.length === 36 ? [qsTr("Try Again"), qsTr("Delete")] : []   // one of ours
            Text {
                required property string modelData
                required property int index
                text: modelData; font: Tokens.footnoteStyleFont; color: Tokens.accent
                Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: go()
                function go() { index === 0 ? Texts.again(b.message.id) : Texts.drop(b.message.id) }
                TapHandler { onTapped: parent.go() }
            }
        }
    }
}
