import QtQuick
import ShelfKit
import ShelfJarvis

// One transcript item: the user's message (Messages-style bubble, attached files listed), Jarvis's answer
// (Markdown), a confirmation sheet (the same ShelfKit ConfirmSheet as Spotlight, on its dark card; answered
// sheets stay as a record), a rich card, an action chip with Undo, a status line, or an error.
Item {
    id: ci
    property var item: ({})
    property int itemIndex: -1
    readonly property string type: item.type || ""
    readonly property var request: type === "request" ? Object.assign({}, item.detail || {}, {
        tool: item.tool, command: item.command, requestId: item.requestId }) : ({})
    implicitHeight: loader.item ? loader.item.implicitHeight : 0
    height: implicitHeight

    Loader {
        id: loader
        width: parent.width
        sourceComponent: ci.type === "user" ? userC : ci.type === "assistant" ? assistantC
                         : ci.type === "request" ? requestC : ci.type === "notice" ? noticeC
                         : ci.type === "card" ? cardC : ci.type === "error" ? errorC : null
    }

    Component { id: cardC; Item { implicitHeight: shown.implicitHeight; JarvisCard { id: shown; height: implicitHeight; item: ci.item; onUsed: (action) => Agent.useCard(ci.item.id, action) } } }

    Component {
        id: userC
        Item {
            implicitHeight: bubble.height
            Rectangle {
                id: bubble
                objectName: "userBubble"
                anchors.right: parent.right
                width: Math.min(parent.width * Tokens.jarvisAppBubbleMaxRatio, col.implicitWidth + 2 * Tokens.jarvisAppBubblePadX)
                height: col.implicitHeight + 2 * Tokens.jarvisAppBubblePadY
                radius: Tokens.jarvisAppBubbleRadius
                color: Tokens.jarvisAppUserBubble
                Column {
                    id: col
                    x: Tokens.jarvisAppBubblePadX; y: Tokens.jarvisAppBubblePadY
                    width: bubble.width - 2 * Tokens.jarvisAppBubblePadX
                    spacing: Tokens.jarvisAppNoticeGap
                    Repeater {
                        model: ci.item.files || []
                        Row {
                            required property var modelData
                            spacing: Tokens.jarvisAppNoticeGap
                            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "doc"; color: Tokens.labelSecondary; pointSize: Tokens.jarvisAppPinGlyph + 2 }
                            Text {
                                text: String(parent.modelData).split("/").pop()
                                font: Tokens.subheadlineStyleEmphasizedFont
                                color: Tokens.labelSecondary
                            }
                        }
                    }
                    Text {
                        id: msg
                        visible: text !== ""
                        width: Math.min(implicitWidth, ci.width * Tokens.jarvisAppBubbleMaxRatio - 2 * Tokens.jarvisAppBubblePadX)
                        text: ci.item.text || ""
                        wrapMode: Text.Wrap
                        font: Tokens.bodyStyleFont
                        color: Tokens.labelPrimary
                    }
                }
            }
        }
    }
    Component {
        id: assistantC
        Text {
            objectName: "assistantText"
            text: ci.item.text || ""
            textFormat: Text.MarkdownText
            wrapMode: Text.WordWrap
            lineHeight: Tokens.jarvisAnswerLineHeight
            font: Tokens.bodyStyleFont
            color: Tokens.labelPrimary
            linkColor: Tokens.accent
            onLinkActivated: (link) => Qt.openUrlExternally(link)
        }
    }
    Component {
        id: requestC
        Rectangle {   // Spotlight's sheet sits on dark glass; here on a dark card, so it reads the same
            objectName: "requestCard"
            implicitHeight: sheet.implicitHeight + 2 * Tokens.jarvisAppCardPadding
            radius: Tokens.jarvisAppCardRadius
            color: Tokens.jarvisAppCard
            ConfirmSheet {
                id: sheet
                x: Tokens.jarvisAppCardPadding; y: Tokens.jarvisAppCardPadding
                width: parent.width - 2 * Tokens.jarvisAppCardPadding
                height: implicitHeight
                request: ci.request
                answered: ci.item.state === "pending" ? "" : (ci.item.state || "")
                onAllow: Agent.confirm(ci.item.requestId, true)
                onDeny: Agent.confirm(ci.item.requestId, false)
            }
        }
    }
    Component {
        id: noticeC
        Item {
            readonly property bool status: ci.item.kind === "status" || ci.item.kind === "screen"
            readonly property bool chip: ci.item.kind === "action" || ci.item.kind === "declined" || ci.item.kind === "undone"
            implicitHeight: status ? statusText.implicitHeight : Tokens.jarvisChipHeight
            Text {
                id: statusText
                visible: parent.status
                text: ci.item.text || ""
                font: Tokens.footnoteStyleFont
                color: Tokens.labelTertiary
            }
            Rectangle {
                visible: parent.chip
                width: chipRow.implicitWidth + 2 * Tokens.jarvisChipPadding
                height: Tokens.jarvisChipHeight
                radius: height / 2
                color: Tokens.jarvisAppChip
                Row {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: Tokens.jarvisHeaderGap
                    SFSymbol {
                        anchors.verticalCenter: parent.verticalCenter
                        name: ci.item.kind === "declined" ? "xmark" : ci.item.kind === "undone" ? "arrow.clockwise" : "checkmark"
                        color: Tokens.labelSecondary
                        pointSize: Tokens.subheadlineStyleFont.pixelSize
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: ci.item.text || ""
                        font: Tokens.subheadlineStyleFont
                        color: Tokens.labelPrimary
                    }
                    Text {
                        objectName: "undo"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !!ci.item.undoId && !ci.item.undone && ci.item.kind === "action"
                        text: qsTr("Undo")
                        font: Tokens.subheadlineStyleEmphasizedFont
                        color: Tokens.accent
                        TapHandler { onTapped: Agent.undo(ci.item.undoId) }
                    }
                }
            }
        }
    }
    Component {
        id: errorC
        Row {
            spacing: Tokens.jarvisHeaderGap
            SFSymbol { id: g; name: "info.circle"; color: Tokens.jarvisDanger; pointSize: Tokens.jarvisHeaderGlyph }
            Column {
                width: ci.width - g.width - parent.spacing
                spacing: Tokens.jarvisHeaderGap
                Text {
                    width: parent.width
                    text: ci.item.text || ""
                    wrapMode: Text.WordWrap
                    font: Tokens.bodyStyleFont
                    color: Tokens.labelPrimary
                }
                Text {   // not set up / signed out / no key: straight to Settings > Jarvis, like the Spotlight card
                    objectName: "jarvisOpenSettings"
                    visible: (ci.item.text || "").indexOf("Settings > Jarvis") >= 0
                    text: qsTr("Open Jarvis Settings\u2026")
                    font: Tokens.bodyStyleFont
                    color: Tokens.accent
                    TapHandler { onTapped: Agent.openSettings() }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}
