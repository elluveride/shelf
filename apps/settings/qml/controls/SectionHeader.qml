import QtQuick
import ShelfKit

// Bold 13 pt section title above a group ("Theme", "Dock"); 20 pt of air above it unless it opens the pane.
Item {
    id: header
    property string text
    property bool first: false
    width: parent ? parent.width : 0
    height: label.y + label.height
    Text {
        id: label
        x: Tokens.settingsGroupPadding
        y: header.first ? 0 : Tokens.settingsHeaderTop
        text: header.text
        font: Tokens.headlineStyleFont
        color: Tokens.labelPrimary
    }
}
