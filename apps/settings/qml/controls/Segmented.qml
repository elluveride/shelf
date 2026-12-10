import QtQuick
import ShelfKit

// Segmented control spanning the pane (Mouse/Trackpad tabs): grey capsule track, the selected segment in accent.
// segments: [{ value, text, reason }]; a segment with a reason is disabled and says why on hover.
Rectangle {
    id: seg
    property var segments: []
    property var value
    signal activated(var value)
    width: parent ? parent.width : 0
    height: Tokens.settingsSegmentHeight
    radius: Tokens.settingsSegmentRadius
    color: Tokens.settingsControl

    Row {
        anchors.fill: parent
        anchors.margins: Tokens.settingsSegmentInset
        Repeater {
            model: seg.segments
            Rectangle {
                id: cell
                required property var modelData
                required property int index
                readonly property bool selected: modelData.value === seg.value
                readonly property bool usable: !modelData.reason
                width: (seg.width - 2 * Tokens.settingsSegmentInset) / seg.segments.length
                height: parent.height
                radius: Tokens.settingsSegmentRadius - Tokens.settingsSegmentInset
                color: selected ? Tokens.accent : "transparent"
                Rectangle {   // divider between two unselected segments
                    visible: cell.index > 0 && !cell.selected && seg.segments[cell.index - 1].value !== seg.value
                    width: 1; height: parent.height * 0.5
                    anchors.verticalCenter: parent.verticalCenter
                    color: Tokens.separator
                }
                Text {
                    anchors.centerIn: parent
                    text: cell.modelData.text
                    font: Tokens.bodyFont
                    color: cell.selected ? "white" : Tokens.labelPrimary
                    opacity: cell.usable ? 1 : 0.45
                }
                TapHandler { enabled: cell.usable; onTapped: if (!cell.selected) seg.activated(cell.modelData.value) }
                HoverHandler { id: hover; enabled: !cell.usable }
                TipBubble { visible: hover.hovered; text: cell.modelData.reason || "" }
            }
        }
    }
}
