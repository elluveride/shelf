import QtQuick
import ShelfKit

// The Dock's section divider: a 1 px line 82 % of the icon size long, across the Dock's axis, centred on the
// un-magnified icons (its cell is icon-sized across the axis, so the Dock's edge alignment keeps it in place).
Item {
    id: sep
    property var host   // the Dock window
    readonly property bool vertical: host ? host.vertical : false
    readonly property real iconSize: host ? host.iconSize : Tokens.dockIconSize
    width: vertical ? iconSize : 1
    height: vertical ? 1 : iconSize
    transform: Translate { x: sep.vertical || !sep.host ? 0 : sep.host.tailShift; y: sep.vertical && sep.host ? sep.host.tailShift : 0 }
    Rectangle {
        x: sep.vertical ? sep.iconSize * 0.09 : 0
        y: sep.vertical ? 0 : sep.iconSize * 0.09
        width: sep.vertical ? sep.iconSize * 0.82 : 1
        height: sep.vertical ? 1 : sep.iconSize * 0.82
        color: Tokens.dockSeparator
    }
}
