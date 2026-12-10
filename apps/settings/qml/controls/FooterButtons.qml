import QtQuick
import ShelfKit

// The right-aligned button strip under a pane's last box ("Advanced…", "Night Shift…", "?").
Item {
    id: footer
    default property alias buttons: row.data
    width: parent ? parent.width : 0
    height: row.height + Tokens.settingsFooterTop
    Row {
        id: row
        anchors.right: parent.right
        y: Tokens.settingsFooterTop
        spacing: Tokens.settingsTrailSpacing
    }
}
