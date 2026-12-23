import QtQuick
import ShelfKit
import ShelfShell

// Jarvis answer card (IDEA.md 5.4 / 7.3): what Spotlight's pill grows into after a hand-off. Header, the question,
// the answer streaming in (Markdown), action chips with Undo, and the confirmation sheet for consequential actions.
// Lives on Spotlight's dark glass, so ink is white at the Spotlight alphas in both appearances.
GlassPanel {
    id: card
    signal allow()
    signal deny()

    readonly property color ink2: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
    readonly property bool hasSheet: Jarvis.request.requestId !== undefined
    readonly property var chips: Jarvis.notices.filter((n) => n.kind === "action" || n.kind === "declined")
    readonly property string shared: { const n = Jarvis.notices.filter((n) => n.kind === "screen"); return n.length ? n[n.length - 1].text : "" }
    readonly property var statusLines: Jarvis.notices.filter((n) => n.kind === "status")
    readonly property string statusText: {
        switch (Jarvis.phase) {
        case "thinking": return statusLines.length ? statusLines[statusLines.length - 1].text + "…" : qsTr("Thinking…")
        case "streaming": return ""
        case "confirm": return qsTr("Waiting for you")
        default: return ""
        }
    }

    implicitHeight: col.implicitHeight + 2 * Tokens.jarvisCardPadding
    height: implicitHeight

    SiriRim {
        anchors.fill: parent
        radius: card.radius
        active: Jarvis.phase === "thinking" || Jarvis.phase === "streaming"
    }
    MouseArea { anchors.fill: parent }   // clicks on the card don't fall through and close Spotlight

    property real contentOpacity: 1   // fades in when the card takes over from Spotlight's results
    Column {
        id: col
        opacity: card.contentOpacity
        x: Tokens.jarvisCardPadding; y: Tokens.jarvisCardPadding
        width: card.width - 2 * Tokens.jarvisCardPadding
        spacing: Tokens.jarvisSectionGap

        Item {   // header: glyph, name, status
            width: parent.width
            height: Math.max(glyph.height, name.implicitHeight)
            SFSymbol { id: glyph; anchors.verticalCenter: parent.verticalCenter; name: "jarvis"; color: "white"; pointSize: Tokens.jarvisHeaderGlyph }
            Text {
                id: name
                x: glyph.width + Tokens.jarvisHeaderGap
                anchors.verticalCenter: parent.verticalCenter
                text: "Jarvis"
                font: Tokens.title3StyleEmphasizedFont
                color: "white"
            }
            Text {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: Math.min(implicitWidth, parent.width - name.x - name.implicitWidth - Tokens.jarvisHeaderGap)
                elide: Text.ElideRight
                text: card.statusText
                font: Tokens.subheadlineStyleFont
                color: Qt.rgba(1, 1, 1, Tokens.jarvisStatusAlpha)
            }
        }

        Text {   // idle: what to try
            width: parent.width
            visible: Jarvis.phase === "idle"
            text: qsTr("Ask anything. Quick ones run right here: “set a timer for 10 minutes”, “turn on dark mode”, “open Finder”.")
            wrapMode: Text.WordWrap
            font: Tokens.bodyStyleFont
            color: card.ink2
        }

        Text {   // the question being answered
            width: parent.width
            visible: Jarvis.question !== ""
            text: Jarvis.question
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            font: Tokens.bodyStyleFont
            color: Qt.rgba(1, 1, 1, Tokens.jarvisQuestionAlpha)
        }

        Row {   // screen awareness: before a question whose window goes along, then what really went
            width: parent.width
            visible: sharing.text !== ""
            spacing: Tokens.jarvisHeaderGap
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "macwindow.on.rectangle"; color: "white"; pointSize: Tokens.subheadlineStyleFont.pixelSize }
            Text {
                id: sharing
                objectName: "jarvisShared"
                width: parent.width - parent.children[0].width - parent.spacing
                text: Jarvis.phase === "idle" ? (Jarvis.sharingApp ? qsTr("Your question will include the %1 window.").arg(Jarvis.sharingApp) : "") : card.shared
                wrapMode: Text.WordWrap
                font: Tokens.subheadlineStyleEmphasizedFont
                color: "white"   // full ink: this line has to be readable over any window
            }
        }

        Flickable {   // streamed answer; follows the end while text arrives
            id: answerView
            width: parent.width
            visible: Jarvis.answer !== ""
            height: Math.min(Tokens.jarvisAnswerMaxHeight, answer.contentHeight)
            contentHeight: answer.contentHeight
            interactive: contentHeight > height
            clip: true
            onContentHeightChanged: if (Jarvis.busy) contentY = Math.max(0, contentHeight - height)
            Text {
                id: answer
                objectName: "jarvisAnswer"
                width: answerView.width
                text: Jarvis.answer
                textFormat: Text.MarkdownText
                wrapMode: Text.WordWrap
                lineHeight: Tokens.jarvisAnswerLineHeight
                font: Tokens.title3StyleFont
                color: "white"
                linkColor: Tokens.accent
                onLinkActivated: (link) => ShellState.openLocation(link)
            }
        }

        Row {   // error (no key, over cap, daemon not running, API trouble)
            width: parent.width
            visible: Jarvis.phase === "error"
            spacing: Tokens.jarvisHeaderGap
            SFSymbol { id: errGlyph; name: Jarvis.offline ? "power" : "info.circle"; color: Tokens.jarvisWarn; pointSize: Tokens.jarvisHeaderGlyph }
            Column {
                width: parent.width - errGlyph.width - parent.spacing
                spacing: Tokens.jarvisHeaderGap
                Text {
                    objectName: "jarvisError"
                    width: parent.width
                    text: Jarvis.errorText
                    wrapMode: Text.WordWrap
                    font: Tokens.title3StyleFont
                    color: "white"
                }
                Text {   // isn't set up / signed out: straight to Settings > Jarvis (Sign in with Claude)
                    objectName: "jarvisOpenSettings"
                    visible: Jarvis.needsSetup
                    text: qsTr("Open Jarvis Settings…")
                    font: Tokens.title3StyleFont
                    color: Tokens.accent
                    TapHandler { onTapped: Jarvis.openSettings() }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }

        Flow {   // reversible actions that ran, with Undo
            width: parent.width
            visible: card.chips.length > 0
            spacing: Tokens.jarvisChipGap
            Repeater {
                model: card.chips
                Rectangle {
                    id: chip
                    required property var modelData
                    readonly property bool canUndo: !!modelData.undoId && !modelData.undoPending
                    width: chipRow.implicitWidth + 2 * Tokens.jarvisChipPadding
                    height: Tokens.jarvisChipHeight
                    radius: height / 2
                    color: Qt.rgba(1, 1, 1, Tokens.jarvisChipFillAlpha)
                    Row {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: Tokens.jarvisHeaderGap
                        SFSymbol {
                            anchors.verticalCenter: parent.verticalCenter
                            name: chip.modelData.kind === "declined" ? "xmark" : "checkmark"
                            color: chip.modelData.kind === "declined" ? card.ink2 : "white"
                            pointSize: Tokens.subheadlineStyleFont.pixelSize
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: chip.modelData.text
                            font: Tokens.subheadlineStyleFont
                            color: chip.modelData.kind === "declined" ? card.ink2 : "white"
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: chip.canUndo
                            text: qsTr("Undo")
                            font: Tokens.subheadlineStyleEmphasizedFont
                            color: Qt.rgba(1, 1, 1, Tokens.jarvisChipUndoAlpha)
                            MouseArea { anchors { fill: parent; margins: -Tokens.jarvisChipGap } onClicked: Jarvis.undo(chip.modelData.undoId) }
                        }
                    }
                }
            }
        }

        ConfirmSheet {
            width: parent.width
            visible: card.hasSheet
            request: Jarvis.request
            onAllow: card.allow()
            onDeny: card.deny()
        }
    }
}
