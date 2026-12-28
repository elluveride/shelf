import QtQuick
import ShelfKit

// Plain text and source code: monospace on a white (dark: near-black) sheet, syntax colours from
// KSyntaxHighlighting when shelf-quicklook was built with it.
Rectangle {
    id: root
    radius: Tokens.quicklookContentRadius
    color: Tokens.quicklookContent
    clip: true
    Flickable {
        id: flick
        Scroller { of: flick }
        anchors.fill: parent
        anchors.margins: Tokens.quicklookTextPadding / 2
        contentWidth: edit.paintedWidth + Tokens.quicklookTextPadding
        contentHeight: edit.paintedHeight + Tokens.quicklookTextPadding
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        TextEdit {
            id: edit
            x: Tokens.quicklookTextPadding / 2
            y: Tokens.quicklookTextPadding / 2
            readOnly: true
            selectByMouse: true
            activeFocusOnPress: false
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.NoWrap
            text: quickLook.text + (quickLook.truncated ? "\n\u2026" : "")
            color: Tokens.quicklookCodeText
            selectionColor: Tokens.textHighlight; selectedTextColor: color
            font.family: Tokens.fontFamilyMono
            font.pixelSize: Tokens.quicklookCodeFontSize
            tabStopDistance: 4 * fm.advanceWidth
            Component.onCompleted: quickLook.highlight(edit.textDocument, Tokens.dark)
            FontMetrics { id: fm; font: edit.font }
        }
    }
    Connections {
        target: Tokens
        function onDarkChanged() { quickLook.highlight(edit.textDocument, Tokens.dark) }
    }
}
