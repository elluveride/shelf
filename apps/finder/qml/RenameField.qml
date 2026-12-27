import QtQuick
import QtQuick.Window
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

    // Views create the field in a Loader with `active: true` as an initial property: that change fires before the
    // Loader parents the item into the window, so focusing there did nothing and typed text went to the view.
    // Start once the field is in the scene (and again whenever it is re-activated).
    function begin() {
        done = false
        touched = false
        input.text = original
        const dot = original.lastIndexOf(".")
        input.select(0, dot > 0 ? dot : original.length)
        Qt.callLater(() => { if (rf.active && !rf.done) input.forceActiveFocus() })
    }
    // A view that reuses its rows can create the field before the row has its new name: the old one would be typed into it,
    // and Return would give the item another item's name.
    property bool touched: false
    onOriginalChanged: if (active && !done && !touched && Window.window) begin()
    onActiveChanged: if (active && Window.window) begin()
    Component.onCompleted: if (active) begin()
    TextInput {
        id: input
        onTextEdited: rf.touched = true
        anchors.fill: parent
        anchors.margins: 2
        font: rf.font
        color: Tokens.labelPrimary
        selectionColor: Tokens.textHighlight
        selectedTextColor: color
        horizontalAlignment: rf.alignment
        clip: true
        // drop focus before the view removes the field: a FocusScope view (columns) would otherwise hand focus
        // back to this dying input and the arrow keys stopped working after a rename
        Keys.onReturnPressed: { rf.done = true; focus = false; rf.committed(text) }
        Keys.onEnterPressed: { rf.done = true; focus = false; rf.committed(text) }
        Keys.onEscapePressed: { rf.done = true; focus = false; rf.canceled() }
        onActiveFocusChanged: if (!activeFocus && rf.active && !rf.done) { rf.done = true; rf.committed(text) }
    }
}
