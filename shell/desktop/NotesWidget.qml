import QtQuick
import ShelfKit
import ShelfShell

// Notes widget (macOS's Note widget, kept local): the note's first line as a bold title in Notes yellow's
// neighbour, the rest underneath. The text lives in the widget's config ("text") and is edited in its Edit "Notes"
// sheet (click the widget or Control-click > Edit "Notes"); Shelf has no Notes app to open instead.
Item {
    id: note
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property string text
    readonly property string title: text.split("\n")[0]
    readonly property string body: text.indexOf("\n") >= 0 ? text.slice(text.indexOf("\n") + 1).trim() : ""

    Row {
        id: header
        spacing: Tokens.widgetsWeatherLineGap * 4
        SFSymbol { name: "note.text"; pointSize: Tokens.widgetsWeatherGlyph; color: note.look.dimmed ? note.look.ink : Tokens.widgetNotesAccent }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Notes"
            font: Tokens.widgetCaptionFont
            color: note.look.dimmed ? note.look.ink : Tokens.widgetNotesAccent
        }
    }
    Column {
        anchors { top: header.bottom; topMargin: Tokens.widgetsWeatherHourGap; left: parent.left; right: parent.right; bottom: parent.bottom }
        spacing: Tokens.widgetsWeatherLineGap * 2
        clip: true
        Text {
            width: parent.width
            text: note.title || "New Note"
            elide: Text.ElideRight
            font: Tokens.widgetNoteTitleFont
            color: note.title ? note.look.ink : note.look.inkSecondary
        }
        Text {
            width: parent.width
            height: parent.height - y
            text: note.text ? note.body : "Click to write a note."
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            maximumLineCount: note.size === "large" ? Tokens.widgetsNoteLines * 2 : Tokens.widgetsNoteLines
            font: Tokens.widgetNoteBodyFont
            color: note.look.inkSecondary
        }
    }
}
