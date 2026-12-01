import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Floating thumbnail bottom-right for 5 s after a capture (5.12): click opens the file (Markup in Preview later),
// swipe/drag right dismisses it immediately (the file is already saved).
Window {
    id: th
    property url file
    property bool shown: false
    width: 200
    height: 140
    color: "transparent"
    title: "shelf-screenshot-thumb"
    visible: false

    Component.onCompleted: {
        LayerShell.configure(th, "shelf-screenshot-thumb", ["bottom", "right"], -1, "overlay", "none",
                             { right: 16, bottom: Tokens.dockIconSize + 2 * Tokens.dockPadding + Tokens.dockBottomMargin + 16 })
        visible = Qt.binding(() => th.shown)
    }
    Connections {
        target: Screenshots
        function onCaptured(f) {
            th.file = f
            th.shown = true
            slideIn.restart()
            hide.restart()
            ShellState.playSound("screenshot")
        }
        function onFailed(reason) { console.warn("screenshot failed:", reason) }
        function onAboutToCapture() { th.shown = false }
    }
    Timer { id: hide; interval: 5000; onTriggered: th.shown = false }

    Item {
        id: card
        width: parent.width; height: parent.height
        NumberAnimation on x { id: slideIn; running: false; from: th.width; to: 0; duration: 220; easing.type: Easing.OutCubic }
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
        DragHandler {
            xAxis.minimum: 0
            yAxis.enabled: false
            onActiveChanged: if (!active) { if (card.x > 40) th.shown = false; else card.x = 0 }
        }
        TapHandler { onTapped: { Qt.openUrlExternally(th.file); th.shown = false } }
    }
}
