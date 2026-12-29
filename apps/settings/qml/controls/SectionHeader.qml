import QtQuick
import ShelfKit

// Bold 13 pt section title above a group ("Theme", "Dock"); 20 pt of air above it unless it opens the pane.
// `detail` is the grey explanation macOS sets under some titles (Notifications > Notification Center).
Item {
    id: header
    property string text
    property string detail
    property bool first: false
    default property alias trailing: trail.data
    width: parent ? parent.width : 0
    height: col.y + col.height - 0.5
    Column {
        id: col
        x: Tokens.settingsGroupPadding
        y: header.first ? 0 : Tokens.settingsHeaderTop
        width: parent.width - 2 * x
        spacing: Tokens.settingsDetailGap
        Text {
            text: header.text
            font: Tokens.settingsSectionFont
            color: Tokens.labelPrimary
        }
        Text {
            visible: header.detail !== ""
            width: parent.width
            text: header.detail
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.WordWrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.settingsDetailLineHeight
        }
    }
    Row {   // e.g. the busy spinner next to "Other Networks"
        id: trail
        anchors.right: parent.right
        anchors.rightMargin: Tokens.settingsGroupPadding
        y: col.y
    }
}
