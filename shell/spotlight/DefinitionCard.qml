import QtQuick
import ShelfKit
import "Actions.js" as Actions

// "define word" in Spotlight (IDEA.md 5.4): the entry as the Dictionary app sets it (27-Golden-Gate-Dictionary.png): the word in
// New York with its pronunciation between bars, the part of speech, the meanings, examples in grey italics. The first
// meanings only: the card has to fit above the Dock without scrolling.
Item {
    id: card
    property var entries: []
    property int senses: Tokens.spotlightDefinitionMaxSenses
    readonly property var shown: Actions.definitionLines(entries, senses)
    readonly property color ink2: Qt.rgba(1, 1, 1, Tokens.spotlightSubtitleAlpha)
    implicitHeight: col.implicitHeight + 2 * Tokens.spotlightDefinitionPadding
    Accessible.role: Accessible.StaticText
    Accessible.name: shown.map((l) => [l.word, l.pos, l.definition].filter((s) => !!s).join(", ")).join(". ")

    Column {
        id: col
        x: Tokens.spotlightDefinitionInset; y: Tokens.spotlightDefinitionPadding
        width: parent.width - 2 * x
        Repeater {
            model: card.shown
            Column {
                id: line
                required property var modelData
                required property int index
                width: parent.width
                Row {   // headword | pronunciation |
                    visible: !!line.modelData.word
                    topPadding: line.index > 0 ? Tokens.spotlightDefinitionGap * 2 : 0
                    spacing: Tokens.spotlightDefinitionGap
                    Text {
                        id: head
                        width: Math.min(implicitWidth, line.width)
                        elide: Text.ElideRight
                        text: line.modelData.word || ""
                        textFormat: Text.PlainText
                        font { family: Tokens.fontFamilySerif; pixelSize: Tokens.title1StyleFont.pixelSize; weight: Font.DemiBold }
                        color: "white"
                    }
                    Text {
                        visible: !!line.modelData.said
                        anchors.baseline: head.baseline
                        width: Math.min(implicitWidth, Math.max(0, line.width - head.width - parent.spacing))
                        elide: Text.ElideRight
                        text: "| " + (line.modelData.said || "") + " |"
                        textFormat: Text.PlainText
                        font: Tokens.title3StyleFont
                        color: card.ink2
                    }
                }
                Text {
                    visible: !!line.modelData.pos
                    topPadding: Tokens.spotlightDefinitionGap
                    text: (line.modelData.pos || "") + (line.modelData.posSaid ? "  | " + line.modelData.posSaid + " |" : "")
                    textFormat: Text.PlainText
                    font: Tokens.title3StyleFont
                    color: card.ink2
                }
                Item {
                    width: parent.width
                    height: meaning.height + Tokens.spotlightDefinitionLineGap
                    Text {
                        visible: line.modelData.number > 0
                        width: Tokens.spotlightDefinitionNumber
                        y: meaning.y
                        text: line.modelData.number
                        font: Tokens.bodyStyleEmphasizedFont
                        color: "white"
                    }
                    Text {
                        id: meaning
                        x: Tokens.spotlightDefinitionNumber; y: Tokens.spotlightDefinitionLineGap
                        width: parent.width - x
                        wrapMode: Text.WordWrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                        text: line.modelData.definition
                        textFormat: Text.PlainText
                        font: Tokens.bodyStyleFont
                        color: "white"
                    }
                }
                Text {
                    visible: !!line.modelData.example
                    x: Tokens.spotlightDefinitionNumber
                    width: parent.width - x
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: line.modelData.example || ""
                    textFormat: Text.PlainText
                    font { family: Tokens.bodyStyleFont.family; pixelSize: Tokens.bodyStyleFont.pixelSize; letterSpacing: Tokens.bodyStyleFont.letterSpacing; italic: true }
                    color: card.ink2
                }
            }
        }
    }
}
