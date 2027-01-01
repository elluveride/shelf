import QtQuick
import ShelfKit

// The Dock's section divider: a 1 px line Tokens.dockSeparatorLength x the icon size long, across the Dock's axis,
// centred on the un-magnified icons (its cell is icon-sized across the axis, so the Dock's edge alignment keeps it in
// place) and in a cell of Dock.sepPitch minus the Grid spacing along it, so it sits centred in the gap (macOS).
Item {
    id: sep
    property var host   // the Dock window
    readonly property bool vertical: host ? host.vertical : false
    readonly property real iconSize: host ? host.iconSize : Tokens.dockIconSize
    readonly property real cell: host ? host.sepPitch - Tokens.dockSpacing : 1
    readonly property real inset: iconSize * (1 - Tokens.dockSeparatorLength) / 2
    width: vertical ? iconSize : cell
    height: vertical ? cell : iconSize
    transform: Translate { x: sep.vertical || !sep.host ? 0 : sep.host.way * sep.host.tailShift; y: sep.vertical && sep.host ? sep.host.tailShift : 0 }
    Rectangle {
        x: sep.vertical ? sep.inset : Math.round((sep.cell - 1) / 2)
        y: sep.vertical ? Math.round((sep.cell - 1) / 2) : sep.inset
        width: sep.vertical ? sep.iconSize - 2 * sep.inset : 1
        height: sep.vertical ? 1 : sep.iconSize - 2 * sep.inset
        color: Tokens.dockSeparator
    }
}
