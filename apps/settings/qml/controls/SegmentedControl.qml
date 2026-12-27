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
    Rectangle {   // the selection, moving from segment to segment
        width: seg.width / Math.max(1, seg.model.length); height: seg.height
        x: seg.currentIndex * width
        visible: seg.currentIndex >= 0 && seg.currentIndex < seg.model.length
        radius: Tokens.settingsSegmentRadius
        color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
        Behavior on x { MotionAnimation { role: "control"; curve: "easeOut" } }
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
                color: "transparent"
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
