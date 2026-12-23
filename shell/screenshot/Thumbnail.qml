import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Floating thumbnail bottom-right for 5 s after a capture (5.12): click opens it in Preview with Markup,
// a swipe right puts it away (the file is already saved), any other drag carries the file.
Window {
    id: th
    property url file
    property bool shown: false
    readonly property real rightInset: 16
    readonly property real bottomInset: Tokens.dockIconSize + 2 * Tokens.dockPadding + Tokens.dockBottomMargin + 16
    width: 200
    height: 140
    color: "transparent"
    title: "shelf-screenshot-thumb"
    visible: false

    Component.onCompleted: {
        LayerShell.configure(th, "shelf-screenshot-thumb", ["bottom", "right"], -1, "overlay", "none",
                             { right: rightInset, bottom: bottomInset })
        visible = Qt.binding(() => th.shown)
    }
    function present(f) {   // Main.qml, on Screenshots.captured
        file = f
        gestures.swipe = 0
        shown = true
        slideIn.restart()
        hide.restart()
        ShellState.playSound("screenshot")
    }
    Connections {
        target: Screenshots
        function onAboutToCapture() { th.shown = false }
    }
    // it stays while its menu is open
    readonly property bool menuOpen: ShellState.openMenu === "context" && ShellState.contextItems.some((i) => i.thumb === true)
    onMenuOpenChanged: menuOpen ? hide.stop() : hide.restart()
    function showMenu(x, y) {
        const f = file.toString()
        ShellState.openContextMenu([{ text: qsTr("Markup"), action: "thumb-markup:" + f, thumb: true },
                                    { text: qsTr("Show in Finder"), action: "reveal-file:" + f },
                                    { separator: true },
                                    { text: qsTr("Ask Jarvis"), action: "ask-file:" + f }],
                                   screen.width - rightInset - width + x, screen.height - bottomInset - height + y, false)
    }
    Connections {
        target: ShellState
        function onThumbnailUsed() { th.shown = false }
    }
    Timer { id: hide; interval: 5000; onTriggered: th.shown = false }

    Item {
        id: card
        width: parent.width; height: parent.height
        transform: Translate { x: gestures.swipe }   // x itself belongs to slideIn
        MotionAnimation on x { id: slideIn; running: false; from: Tokens.reduceMotion ? 0 : th.width; to: 0; role: "panel" }
        Rectangle {
            anchors.fill: parent
            radius: 10
            color: "white"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.18)
            Image {
                anchors { fill: parent; margins: 3 }
                source: th.file
                fillMode: Image.PreserveAspectCrop
                sourceSize: Qt.size(400, 280)
                asynchronous: true
                cache: false
            }
        }
        opacity: gestures.carrying ? 0 : 1
        ThumbnailGestures {
            id: gestures
            anchors.fill: parent
            picture: card
            file: th.file
            onMenuRequested: (x, y) => th.showMenu(x, y)
            onBusyChanged: busy || th.menuOpen ? hide.stop() : hide.restart()   // dropped nowhere: it stays a while
            onOpened: {
                if (!AppsModel.launch("org.shelf.preview", ["--markup", th.file.toString()])) Qt.openUrlExternally(th.file)
                th.shown = false
            }
            onPutAway: th.shown = false
            onDelivered: th.shown = false
        }
    }
}
