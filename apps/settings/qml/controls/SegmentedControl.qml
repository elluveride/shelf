import QtQuick
import ShelfKit

// Golden Gate full-width segmented control (Sound > Output | Input, Battery > Last 24 Hours | Last 10 Days):
// grey track, the selected segment filled with the accent and white label. Left/Right move the selection.
Item {
    id: seg
    property var model: []
    property int currentIndex: 0
    signal activated(int index)
    implicitHeight: Tokens.settingsSegmentHeight
    height: implicitHeight
    activeFocusOnTab: enabled
    Keys.onLeftPressed: if (currentIndex > 0) activated(currentIndex - 1)
    Keys.onRightPressed: if (currentIndex < model.length - 1) activated(currentIndex + 1)
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity

    Rectangle {
        id: track
        anchors.fill: parent
        radius: Tokens.settingsSegmentRadius
        color: Tokens.settingsControl
        FocusRing { target: seg; targetRadius: Tokens.settingsSegmentRadius }
    }
    Row {
        anchors.fill: parent
        Repeater {
            model: seg.model
            Rectangle {
                id: cell
                required property var modelData
                required property int index
                readonly property bool selected: index === seg.currentIndex
                width: seg.width / Math.max(1, seg.model.length); height: seg.height
                radius: Tokens.settingsSegmentRadius
                color: selected ? Tokens.accent : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: cell.modelData
                    font: Tokens.bodyFont
                    color: cell.selected ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
                }
                TapHandler {
                    enabled: seg.enabled
                    onTapped: if (!cell.selected) seg.activated(cell.index)
                }
            }
        }
    }
}
