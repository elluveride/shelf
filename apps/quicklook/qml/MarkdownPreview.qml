import QtQuick
import ShelfKit

// Markdown, rendered (CommonMark + GitHub tables/task lists via Qt's Markdown importer).
Rectangle {
    id: root
    radius: Tokens.quicklookContentRadius
    color: Tokens.quicklookContent
    clip: true
    Flickable {
        id: scrolled
        Scroller { of: scrolled }
        anchors.fill: parent
        anchors.margins: Tokens.quicklookTextPadding / 2
        contentWidth: width
        contentHeight: md.implicitHeight + Tokens.quicklookTextPadding
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Text {
            id: md
            x: Tokens.quicklookTextPadding
            y: Tokens.quicklookTextPadding / 2
            width: parent.width - 2 * Tokens.quicklookTextPadding
            textFormat: Text.MarkdownText
            wrapMode: Text.Wrap
            text: quickLook.text
            color: Tokens.quicklookCodeText
            linkColor: Tokens.accent
            font.family: Tokens.fontFamilyText
            font.pixelSize: Tokens.quicklookBodyFontSize
            lineHeight: 1.15
            onLinkActivated: (link) => Qt.openUrlExternally(link)
        }
    }
}
