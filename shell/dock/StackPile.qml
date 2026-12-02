import QtQuick
import ShelfKit
import ShelfShell

// A folder shown "as Stack" in the Dock: its newest items piled up, the newest on top (macOS Dock tile).
Item {
    id: pile
    property FolderStack stack
    property real size: 48
    width: size; height: size
    readonly property int shown: stack ? Math.min(3, stack.count) : 0
    property int rev: 0   // bumped when the folder changes; part of get()'s argument so the binding re-reads
    Repeater {
        model: pile.shown
        delegate: FileIcon {
            required property int index
            readonly property var entry: pile.stack.get(pile.shown - 1 - index + pile.rev * 0)   // bottom of the pile first
            readonly property int depth: pile.shown - 1 - index                     // 0 = newest (top)
            size: pile.size * 0.92
            x: (pile.size - size) / 2 + [0, -2, 2][depth]
            y: (pile.size - size) / 2 - depth * 2
            rotation: [0, -7, 6][depth]
            url: entry.url || ""
            iconName: entry.iconName || ""
            fileName: entry.name || ""
            isImage: !!entry.isImage
        }
    }
    // re-read when the folder changes (get() isn't a binding source)
    Connections { target: pile.stack; function onOptionsChanged() { pile.rev++ } }   // reload() always emits it
}
