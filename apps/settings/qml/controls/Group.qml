import QtQuick
import ShelfKit

// A grouped inset box (Golden Gate: #F7F7F7 on the white content, radius 12). Rows get a hairline between them.
Rectangle {
    id: group
    default property alias content: col.data
    width: parent ? parent.width : 0
    height: col.height
    radius: Tokens.settingsGroupRadius
    color: Tokens.settingsGroup

    function relayout() {
        let first = true
        for (let i = 0; i < col.children.length; ++i) {
            const c = col.children[i]
            if (c.topSeparator === undefined)
                continue
            c.topSeparator = c.visible && !first
            if (c.visible)
                first = false
        }
    }

    Column {
        id: col
        width: parent.width
        onChildrenChanged: Qt.callLater(group.relayout)
    }
    Component.onCompleted: relayout()
}
