import QtQuick
import ShelfKit
import ShelfShell

Item {
    id: it
    property var app
    property real size: 48
    property real maxSize: size         // largest magnified size: icons decode once at this size
    property var running: null          // { appId, wlId } when the app has windows
    readonly property bool isRunning: running !== null
    property bool pinned: false
    // a folder in the Dock (Stacks): click opens it, the tile shows a pile of its newest items "as Stack"
    property FolderStack stack: null
    readonly property bool stackOpen: stack !== null && ShellState.openStack === app.appId
    readonly property bool showPile: stack !== null && !stackOpen && stack.displayAs === "stack" && stack.count > 0
    signal stackClicked(Item item)
    // macOS bounces the Downloads stack once when a download finishes (com.apple.DownloadFileFinished)
    Connections {
        target: it.stack
        function onItemArrived() { bounceOnce.restart() }
    }
    property Item bubbleParent
    // The Dock window (its hoverX = pointer x, -1 when the pointer isn't over the Dock). The name bubble follows it
    // rather than this item's own MouseArea: containsMouse could stay stuck after the pointer left a layer surface
    // (fast exits, the other screen), which left stale bubbles over several icons at once.
    property var host: null
    readonly property bool pointerOver: {
        if (!host || host.hoverX < 0) return false
        const p = it.mapToItem(null, 0, 0)
        void it.width   // re-check when magnification resizes the icon
        return host.hoverX >= p.x && host.hoverX < p.x + it.width
    }
    signal contextMenu(Item item)
    // drag (5.2): pointer position in bubbleParent (dock window) coordinates
    property bool draggable: false
    property bool dragging: false
    signal dragMoved(Item item, point pos)
    signal dragEnded(Item item)
    width: size
    height: size
    // magnification moves/resizes icons under the pointer: keep the bubble attached
    onSizeChanged: if (bubble.visible) bubble.place()
    onXChanged: if (bubble.visible) bubble.place()

    Rectangle {   // an open stack's tile: a glass square with a chevron pointing down at it (refs stacks-*-open)
        visible: it.stackOpen
        x: it.size * 0.09; y: icon.y + it.size * 0.09
        width: it.size * 0.82; height: width; radius: width * 0.225
        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.55)
        border.width: 1; border.color: Qt.rgba(1, 1, 1, Tokens.dark ? 0.22 : 0.7)
        SFSymbol { anchors.centerIn: parent; name: "chevron.down"; pointSize: it.size * 0.32
                   color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(0, 0, 0, 0.7) }
    }
    StackPile {
        visible: it.showPile
        stack: it.stack
        size: it.size
        maxSize: it.maxSize
        y: icon.y
        opacity: icon.opacity
    }
    AppIcon {
        id: icon
        visible: !it.showPile && !it.stackOpen
        name: it.app.icon
        size: it.size
        maxSize: it.maxSize
        y: 0
        opacity: it.dragging ? 0 : ma.pressed ? 0.7 : 1   // the Dock draws a ghost while dragging
        SequentialAnimation {   // launch bounce: two hops, the second smaller (macOS)
            id: bounce
            MotionAnimation { target: icon; property: "y"; to: -it.size * Tokens.dockBounceLaunch[0][0]; duration: Tokens.dockBounceLaunch[0][1]; curve: "ballisticUp" }
            MotionAnimation { target: icon; property: "y"; to: 0; duration: Tokens.dockBounceLaunch[0][1]; curve: "ballisticDown" }
            MotionAnimation { target: icon; property: "y"; to: -it.size * Tokens.dockBounceLaunch[1][0]; duration: Tokens.dockBounceLaunch[1][1]; curve: "ballisticUp" }
            MotionAnimation { target: icon; property: "y"; to: 0; duration: Tokens.dockBounceLaunch[1][1]; curve: "ballisticDown" }
        }
        SequentialAnimation {
            id: bounceOnce
            MotionAnimation { target: icon; property: "y"; to: -it.size * Tokens.dockBounceAttention[0][0]; duration: Tokens.dockBounceAttention[0][1]; curve: "ballisticUp" }
            MotionAnimation { target: icon; property: "y"; to: 0; duration: Tokens.dockBounceAttention[0][1]; curve: "ballisticDown" }
        }
    }
    Rectangle {   // running indicator (Settings > Desktop & Dock > Show indicators for open applications)
        visible: it.isRunning && ShellSettings.dockIndicators
        width: Tokens.dockRunningDot; height: width; radius: width / 2
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.bottom; topMargin: 2 }
        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.8) : Qt.rgba(0, 0, 0, 0.7)
    }

    // name bubble above the hovered icon
    Rectangle {
        id: bubble
        parent: it.bubbleParent
        visible: it.pointerOver && !ma.pressed && !it.dragging && ShellState.openMenu !== "context"
        onVisibleChanged: if (visible) place()

        // mapToItem isn't reactive (and the compiler drops dependency-only operands), so place it when it appears
        property point at
        function place() { at = it.mapToItem(it.bubbleParent, it.width / 2, 0) }
        x: Math.max(2, Math.min(parent.width - width - 2, at.x - width / 2))
        y: at.y - height - 12
        width: name.implicitWidth + 20
        height: 26
        radius: 8
        color: Tokens.dark ? Qt.rgba(0.16, 0.16, 0.17, 0.92) : Qt.rgba(0.97, 0.97, 0.97, 0.92)
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.10)
        Text { id: name; anchors.centerIn: parent; text: it.app.name; font: Tokens.bodyFont; color: Tokens.labelPrimary }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        pressAndHoldInterval: 500
        property point pressAt
        onPressAndHold: if (!it.dragging) it.contextMenu(it)   // long-press = menu, as on macOS
        onPressed: (m) => pressAt = Qt.point(m.x, m.y)
        onPositionChanged: (m) => {
            if (!pressed || !it.draggable || !(m.buttons & Qt.LeftButton)) return
            if (!it.dragging && Math.hypot(m.x - pressAt.x, m.y - pressAt.y) < 6) return
            it.dragging = true
            it.dragMoved(it, mapToItem(it.bubbleParent, m.x, m.y))
        }
        onReleased: if (it.dragging) { it.dragging = false; it.dragEnded(it) }
        onCanceled: if (it.dragging) { it.dragging = false; it.dragEnded(it) }
        onClicked: (m) => {
            if (it.dragging) return
            if (m.button === Qt.RightButton || (m.modifiers & Qt.ControlModifier)) { it.contextMenu(it); return }
            const id = it.app.appId
            if (id === "apps") { ShellState.ToggleApps(); return }
            if (it.stack) { it.stackClicked(it); return }
            if (id === "trash") { ShellState.openTrash(); return }
            // 5.2: click launches, or activates and raises all the app's windows
            if (it.running && it.running.wlId && WindowTracker.activateApp(it.running.wlId)) return
            // Finder is always "running" (it owns the desktop) but may have no window: like macOS, open one.
            // Settings > Desktop & Dock > Animate opening applications
            if (AppsModel.launch(id) && ShellSettings.dockLaunchAnimation) bounce.restart()
        }
    }
}
