import QtQuick
import ShelfKit

// Golden Gate Spotlight search pill (SPEC-spotlight-apps.md 1.2), shared by Spotlight and the Apps view:
// 520 x 86 capsule, near-black vertical gradient with a 0.5pt grey rim, SF Pro Display 23 query, white caret.
// Optional leading glyph (Apps: App Store "A"), a scope token before the text, and a trailing mic or "•••".
Item {
    id: pill
    width: Tokens.spotlightWidth
    height: Tokens.spotlightHeight

    property string glyph: ""              // leading SF Symbol (Apps / Actions modes)
    property string placeholder: "Search or Ask"
    property color placeholderColor: Qt.rgba(1, 1, 1, Tokens.spotlightPlaceholderAlpha)
    property string token: ""              // scope/category token shown before the query
    property string trailing: "mic"        // "mic" (only while empty) | "ellipsis" | ""
    property alias field: input
    property alias text: input.text
    signal keyPressed(var event)
    signal micClicked()

    readonly property real textX: glyph ? Tokens.spotlightGlyphInset + Tokens.spotlightGlyphWidth + Tokens.spotlightGlyphTextGap
                                        : Tokens.spotlightTextInset

    Rectangle {   // 0.5pt rim: grey at the top, fainter and lighter at the bottom (fill sits 1px inside it)
        anchors.fill: parent
        radius: height / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, Tokens.spotlightPillRimTopAlpha) }
            GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, Tokens.spotlightPillRimBottomAlpha) }
        }
    }
    Rectangle {
        anchors { fill: parent; margins: 1 }
        radius: height / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(Tokens.spotlightPillTopGrey / 255, Tokens.spotlightPillTopGrey / 255, Tokens.spotlightPillTopGrey / 255, Tokens.reduceTransparency ? Tokens.spotlightReducedPillTopAlpha : Tokens.spotlightPillTopAlpha) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, Tokens.reduceTransparency ? Tokens.spotlightReducedPillBottomAlpha : Tokens.spotlightPillBottomAlpha) }
        }
    }
    MouseArea { anchors.fill: parent; onPressed: input.forceActiveFocus() }

    SFSymbol {
        id: lead
        visible: pill.glyph !== ""
        x: Tokens.spotlightGlyphInset
        anchors.verticalCenter: parent.verticalCenter
        name: pill.glyph
        pointSize: Tokens.spotlightGlyphWidth / 1.25
        color: Qt.rgba(1, 1, 1, Tokens.spotlightGlyphAlpha)
    }

    Rectangle {
        id: tok
        visible: pill.token !== ""
        x: pill.textX + Tokens.spotlightTokenOffset
        anchors.verticalCenter: parent.verticalCenter
        width: visible ? tokText.implicitWidth + Tokens.spotlightTokenPadLeft + Tokens.spotlightTokenPadRight : 0
        height: Tokens.spotlightTokenHeight
        radius: Tokens.spotlightTokenRadius
        color: Qt.rgba(1, 1, 1, Tokens.spotlightTokenFillAlpha)
        Text {
            id: tokText
            x: Tokens.spotlightTokenPadLeft
            anchors.verticalCenter: parent.verticalCenter
            text: pill.token
            font: Tokens.spotlightQueryFont
            color: "white"
        }
    }

    TextInput {
        id: input
        x: tok.visible ? tok.x + tok.width + Tokens.spotlightTokenCaretGap : pill.textX
        anchors.verticalCenter: parent.verticalCenter
        width: trail.x - x - Tokens.spotlightFieldTrailingGap
        font: Tokens.spotlightQueryFont
        color: "white"
        selectionColor: Tokens.accent
        clip: true
        cursorDelegate: Item {
            width: Tokens.spotlightCaretWidth
            visible: input.activeFocus
            Rectangle {   // soft glow
                anchors.centerIn: parent
                width: Tokens.spotlightCaretWidth + 4; height: Tokens.spotlightCaretHeight + 2
                radius: width / 2
                color: Qt.rgba(1, 1, 1, Tokens.spotlightTokenCloseAlpha)
            }
            Rectangle {
                anchors.centerIn: parent
                width: Tokens.spotlightCaretWidth; height: Tokens.spotlightCaretHeight
                radius: 1
                color: "white"
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: !input.text && !input.preeditText && pill.token === ""
            text: pill.placeholder
            font: input.font
            color: pill.placeholderColor
        }
        Keys.onPressed: (e) => pill.keyPressed(e)
    }

    Item {
        id: trail
        anchors.verticalCenter: parent.verticalCenter
        x: pill.width - (pill.trailing === "ellipsis" ? Tokens.spotlightTrailingInset : Tokens.spotlightMicInset) - width
        width: pill.trailing === "ellipsis" ? Tokens.spotlightEllipsisWidth : mic.width
        height: width
        SFSymbol {
            id: mic
            anchors.centerIn: parent
            visible: pill.trailing === "mic" && !input.text && pill.token === ""
            name: "mic"; pointSize: Tokens.spotlightMicSize
            color: Qt.rgba(1, 1, 1, Tokens.spotlightMicAlpha)
            MouseArea { anchors { fill: parent; margins: -10 } onClicked: pill.micClicked() }
        }
        SFSymbol {
            anchors.centerIn: parent
            visible: pill.trailing === "ellipsis"
            name: "ellipsis"; pointSize: Tokens.spotlightEllipsisWidth * 24 / 17.5 / 1.25
            color: Qt.rgba(1, 1, 1, Tokens.spotlightEllipsisAlpha)
        }
    }
}
