import QtQuick
import ShelfKit

// One row of a Group: label (+ optional detail line and pane-style icon) on the left, controls on the right.
// Disabled rows (settings Shelf can't apply yet) are dimmed and ignore input, never silently do nothing.
Item {
    id: row
    property string label
    property string detail
    property string icon
    property string iconColor: "grey"
    property bool topSeparator: false
    property bool alignTop: false
    property real minHeight: Tokens.settingsItemHeight
    property color labelColor: Tokens.labelPrimary
    property bool clickable: false
    signal clicked()
    default property alias trailing: trail.data
    readonly property real pad: Tokens.settingsGroupPadding
    readonly property real textX: icon !== "" ? pad + Tokens.settingsLinkIcon + pad : pad

    width: parent ? parent.width : 0
    height: Math.max(minHeight, texts.height + 2 * Math.round((Tokens.settingsItemHeight - labelText.height) / 2),
                     alignTop ? trail.height + 2 * pad : trail.height + pad)
    onVisibleChanged: if (parent && parent.parent && parent.parent.relayout) parent.parent.relayout()

    TapHandler {
        enabled: row.clickable && row.enabled
        onTapped: row.clicked()
    }
    Rectangle {
        visible: row.topSeparator
        x: row.pad; width: parent.width - 2 * row.pad; height: 1
        color: Tokens.separator
    }
    PaneIcon {
        visible: row.icon !== ""
        x: row.pad; anchors.verticalCenter: parent.verticalCenter
        size: Tokens.settingsLinkIcon; symbol: row.icon; tint: row.iconColor
        opacity: row.enabled ? 1 : 0.45
    }
    Column {
        id: texts
        x: row.textX
        y: row.alignTop ? Math.round((Tokens.settingsItemHeight - labelText.height) / 2) : Math.round((row.height - height) / 2)
        width: Math.max(0, trail.x - x - 16)
        spacing: 2
        opacity: row.enabled ? 1 : 0.45
        Text {
            id: labelText
            width: parent.width
            text: row.label
            font: Tokens.bodyFont
            color: row.labelColor
            elide: Text.ElideRight
        }
        Text {
            visible: row.detail !== ""
            width: parent.width
            text: row.detail
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.WordWrap
        }
    }
    Row {
        id: trail
        anchors.right: parent.right
        anchors.rightMargin: row.pad
        y: row.alignTop ? row.pad : Math.round((row.height - height) / 2)
        spacing: 8
        opacity: row.enabled ? 1 : 0.45
    }
}
