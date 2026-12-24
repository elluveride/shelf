import QtQuick

// What a screenshot's floating thumbnail does with the pointer (shelf-screenshot and the shell's Cmd+Shift+3/4 one):
// a click opens it, a swipe to the right puts it away, any other drag carries the file itself.
MouseArea {
    id: area
    property url file
    property Item picture: parent      // drawn under the pointer while the file is dragged
    property real swipe: 0             // how far to the right it has been pulled
    readonly property bool busy: pressed || carrying
    property bool carrying: false
    signal opened()
    signal putAway()
    signal delivered()                 // dropped on something that took it
    signal menuRequested(real x, real y)   // the secondary button, in this item's coordinates
    acceptedButtons: Qt.LeftButton | Qt.RightButton

    property point from
    property string gesture: ""        // "" (a click so far) | swipe | file
    onPressed: mouse => {
        if (mouse.button === Qt.RightButton) { gesture = "menu"; menuRequested(mouse.x, mouse.y); return }
        gesture = ""
        swipe = 0
        from = mapToItem(null, mouse.x, mouse.y)
    }
    onPositionChanged: mouse => {
        const p = mapToItem(null, mouse.x, mouse.y), dx = p.x - from.x, dy = p.y - from.y
        if (gesture === "" && Math.hypot(dx, dy) >= Application.styleHints.startDragDistance) {
            gesture = dx > Math.abs(dy) ? "swipe" : "file"
            if (gesture === "file") carry()
        }
        if (gesture === "swipe") swipe = Math.max(0, dx)
    }
    onReleased: {
        if (gesture === "") opened()
        else if (gesture === "swipe") putAway()
    }
    onCanceled: swipe = 0

    function carry() {
        carrying = true
        if (!picture.grabToImage(result => { carrier.Drag.imageSource = result.url; Qt.callLater(carrier.begin) }))
            Qt.callLater(carrier.begin)
    }
    Item {
        id: carrier
        Drag.dragType: Drag.Automatic
        // like Finder's: the place it lands decides (a folder moves it, an app takes a copy)
        Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
        Drag.proposedAction: Qt.MoveAction
        Drag.onDragFinished: action => {
            Drag.active = false
            area.carrying = false
            if (action !== Qt.IgnoreAction) area.delivered()
        }
        function begin() {
            Drag.mimeData = { "text/uri-list": area.file.toString() }
            Drag.active = true   // runs a nested event loop: never inside the press's own handler
        }
    }
}
