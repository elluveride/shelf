import QtQuick
import ShelfKit
import ShelfJarvis

// The open conversation: items from the daemon's transcript, following the end while an answer streams.
// Empty: the Jarvis glyph and what to try (or that the daemon isn't running).
Item {
    id: tr

    ListView {
        id: view
        Scroller { of: view }
        objectName: "transcriptView"
        anchors.fill: parent
        anchors.topMargin: 0
        topMargin: Tokens.jarvisAppContentMargin
        bottomMargin: Tokens.jarvisAppContentMargin
        spacing: Tokens.jarvisAppMessageGap
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // a switch says what was turned on and turns it back: no chip with the same words beside it
        model: Agent.transcript.filter((it, i, all) => !(it.type === "notice" && it.kind === "action" && i > 0 && all[i - 1].type === "card" && all[i - 1].kind === "setting"))
        delegate: Item {   // ListView owns the delegate's x; centre the column inside a full-width row
            id: row
            required property var modelData
            required property int index
            width: view.width
            height: chat.height
            ChatItem {
                id: chat
                item: row.modelData
                itemIndex: row.index
                x: Math.max(Tokens.jarvisAppContentMargin, (view.width - width) / 2)
                width: Math.min(Tokens.jarvisAppContentMaxWidth, view.width - 2 * Tokens.jarvisAppContentMargin)
            }
        }
        onCountChanged: Qt.callLater(() => view.positionViewAtEnd())
        onContentHeightChanged: if (Agent.busy) Qt.callLater(() => view.positionViewAtEnd())
        footer: Item {
            width: view.width
            height: Agent.busy && Agent.status ? Tokens.jarvisAppSectionHeight + Tokens.jarvisAppMessageGap : 0
            Text {
                visible: parent.height > 0
                x: Math.max(Tokens.jarvisAppContentMargin, (view.width - Tokens.jarvisAppContentMaxWidth) / 2)
                anchors.bottom: parent.bottom
                text: Agent.status
                font: Tokens.subheadlineStyleFont
                color: Tokens.labelSecondary
            }
        }
    }

    Column {   // empty state
        visible: view.count === 0
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Tokens.jarvisAppContentMargin, Tokens.jarvisAppContentMaxWidth * 0.7)
        spacing: Tokens.jarvisAppEmptyGap
        SFSymbol {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "jarvis"; pointSize: Tokens.jarvisAppEmptyGlyph
            color: Agent.daemonRunning ? Tokens.accent : Tokens.labelTertiary
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: Agent.attachments.length ? Agent.attachments.length === 1 ? (Agent.isPicture(Agent.attachments[0]) ? qsTr("Ask about this picture") : qsTr("Ask about this file"))
                  : qsTr("Ask about %1 files").arg(Agent.attachments.length) : qsTr("Ask Jarvis anything")
            font: Tokens.title2StyleEmphasizedFont
            color: Tokens.labelPrimary
        }
        Text {
            objectName: "emptyDetail"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: !Agent.daemonRunning
                  ? qsTr("Jarvis starts when you ask. If no answer comes, check Jarvis in System Settings.")
                  : Agent.attachments.length
                    ? qsTr("Nothing is sent until you send your question. The contents go along with it. Anything Jarvis then wants to change still asks you first.")
                    : qsTr("Quick ones run on this computer: timers, volume, Dark Mode, opening apps. Anything that changes files or runs commands asks you first. Hold ⌥Space to talk.")
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
        }
    }
}
