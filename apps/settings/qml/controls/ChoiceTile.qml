import QtQuick
import ShelfKit

// A picture choice with a caption (Appearance Light/Dark/Auto, icon style): accent ring when selected,
// caption bold when selected and secondary otherwise.
Item {
    id: tile
    property string caption
    property bool selected: false
    property real tileWidth: Tokens.settingsModeTileWidth
    property real tileHeight: Tokens.settingsModeTileHeight
    property real ringRadius: 7
    default property alias art: frame.data
    signal clicked()
    width: tileWidth + 6
    height: tileHeight + 6 + 4 + cap.height

    Rectangle {
        visible: tile.selected
        width: tile.tileWidth + 6; height: tile.tileHeight + 6
        radius: tile.ringRadius + 3
        color: "transparent"
        border.width: 3
        border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
    }
    Item {
        id: frame
        x: 3; y: 3
        width: tile.tileWidth; height: tile.tileHeight
    }
    Text {
        id: cap
        anchors.horizontalCenter: parent.horizontalCenter
        y: tile.tileHeight + 6 + 4
        text: tile.caption
        font: tile.selected ? Tokens.subheadlineStyleEmphasizedFont : Tokens.subheadlineStyleFont
        color: tile.selected ? Tokens.labelPrimary : Tokens.labelSecondary
    }
    TapHandler {
        enabled: tile.enabled
        onTapped: tile.clicked()
    }
}
