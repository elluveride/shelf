import QtQuick
import ShelfKit

// In-place rename field (Enter commits, Esc cancels, focus loss commits). Like Finder, the name is selected
// without its extension.
Rectangle {
    id: rf
    property bool active: false
    property string original
    property font font: Tokens.finderLabelFont
    property int alignment: TextInput.AlignHCenter
    signal committed(string text)
    signal canceled()
    height: input.contentHeight + 4
    color: Tokens.finderContent
    border.width: 1
    border.color: Tokens.accent
    radius: 3
    property bool done: false

    onActiveChanged: {
        if (!active) return
        done = false
        input.text = original
        const dot = original.lastIndexOf(".")
        input.forceActiveFocus()
        input.select(0, dot > 0 ? dot : original.length)
    }
    TextInput {
        id: input
        anchors.fill: parent
        anchors.margins: 2
        font: rf.font
        color: Tokens.labelPrimary
        selectionColor: Tokens.accent
        selectedTextColor: "white"
        horizontalAlignment: rf.alignment
        clip: true
        Keys.onReturnPressed: { rf.done = true; rf.committed(text) }
        Keys.onEnterPressed: { rf.done = true; rf.committed(text) }
        Keys.onEscapePressed: { rf.done = true; rf.canceled() }
        onActiveFocusChanged: if (!activeFocus && rf.active && !rf.done) { rf.done = true; rf.committed(text) }
    }
}
