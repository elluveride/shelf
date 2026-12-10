import QtQuick
import ShelfKit

// A Group row for a setting Shelf can't apply yet: shown like macOS but dimmed, and hovering it says why
// (`reason`). Same interface as SettingRow for the Group (topSeparator) and trailing controls.
Item {
    id: tip
    property string reason
    property alias label: row.label
    property alias detail: row.detail
    property alias icon: row.icon
    property alias iconColor: row.iconColor
    property alias minHeight: row.minHeight
    property alias indent: row.indent
    property alias alignTop: row.alignTop
    property bool topSeparator: false
    default property alias trailing: row.trailing
    width: parent ? parent.width : 0
    height: row.height
    onVisibleChanged: if (parent && parent.parent && parent.parent.relayout) parent.parent.relayout()

    SettingRow {
        id: row
        width: tip.width
        enabled: false
        topSeparator: tip.topSeparator
    }
    HoverHandler { id: hover; enabled: tip.reason !== "" }
    TipBubble { visible: hover.hovered; text: tip.reason }
}
