import QtQuick
import ShelfKit
import ShelfShell

// A folder shown "as Stack" in the Dock (ref stacks-tahoe-tile-display-as-stack-zoom4x): up to three of its first
// items (sort order) piled up, untilted and centred; each layer behind is ~5 pt narrower and peeks out above.
Item {
    id: pile
    property FolderStack stack
    property real size: 48
    property real maxSize: size
    width: size; height: size
    readonly property int shown: stack ? Math.min(3, stack.count) : 0
    property int rev: 0   // bumped when the folder changes; part of get()'s argument so the bindings re-read
    readonly property real k: size / Tokens.dockIconSize    // magnification scale
    Repeater {
        model: pile.shown
        delegate: FileIcon {
            required property int index
            readonly property int depth: pile.shown - 1 - index                     // drawn back to front; 0 = front
            readonly property var entry: pile.stack.get(depth + pile.rev * 0)
            size: pile.size - depth * Tokens.stackPileShrink * pile.k
            maxSize: pile.maxSize
            x: (pile.size - size) / 2
            y: (pile.size - size) - depth * Tokens.stackPilePeek * pile.k
            url: entry.url || ""
            iconName: entry.iconName || ""
            fileName: entry.name || ""
            isImage: !!entry.isImage
        }
    }
    Connections { target: pile.stack; function onOptionsChanged() { pile.rev++ } }   // reload() always emits it
}
