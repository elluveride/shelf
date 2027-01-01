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

    Rectangle {   // the selection, moving from segment to segment
        readonly property int at: seg.segments.findIndex((s) => s.value === seg.value)
        visible: at >= 0
        width: (seg.width - 2 * Tokens.settingsSegmentInset) / Math.max(1, seg.segments.length)
        height: parent.height - 2 * Tokens.settingsSegmentInset
        x: Tokens.settingsSegmentInset + Math.max(0, at) * width; y: Tokens.settingsSegmentInset
        radius: Tokens.settingsSegmentRadius - Tokens.settingsSegmentInset
        color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
        Behavior on x { MotionAnimation { role: "control"; curve: "easeOut" } }
    }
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
                color: "transparent"
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.text
                Accessible.checked: selected
                Accessible.onPressAction: if (usable && !selected) seg.activated(modelData.value)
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
                HelpTag { wanted: hover.hovered; text: cell.modelData.reason || "" }
            }
        }
    }
}
