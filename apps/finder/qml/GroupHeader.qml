import QtQuick
import ShelfKit

// A heading of View > Use Groups
Item {
    property string title
    height: Tokens.finderGroupHeader
    Text {
        x: Tokens.finderListInset + 6
        anchors.bottom: parent.bottom; anchors.bottomMargin: 5
        text: parent.title
        font: Tokens.subheadlineStyleEmphasizedFont
        color: Tokens.labelSecondary
    }
    Rectangle {
        anchors.bottom: parent.bottom
        x: Tokens.finderListInset; width: parent.width - 2 * x; height: 1
        color: Tokens.finderDivider
    }
}
