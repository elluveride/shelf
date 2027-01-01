import QtQuick
import QtQuick.Effects
import ShelfKit
import ShelfShell

Item {
    id: it
    property var app
    readonly property bool keyed: !!host && host.keyTile === it   // Ctrl+F3
    readonly property string accessibleName: (window && window.title) || (app && app.name) || ""   // KeyboardAccess
    property real size: 48
    property real maxSize: size         // largest magnified size: icons decode once at this size
    property var running: null          // { appId, wlId } when the app has windows
    // the Dock's screen edge ("bottom" | "left" | "right"): where the bubble, the running dot and the bounce go
    property string edge: "bottom"
    readonly property bool vertical: edge !== "bottom"
    // unit vector pointing away from the screen edge (bounce direction, magnified icons grow this way)
    readonly property real outX: edge === "left" ? 1 : edge === "right" ? -1 : 0
    readonly property real outY: vertical ? 0 : -1
    // a minimized window's own tile (Settings > Desktop & Dock > Minimize windows into application icon off):
    // { uuid, appId (Wayland), title }; the tile shows the window's thumbnail with the app icon as a badge
    property var window: null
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
        function onItemArrived() { it.bounce(Tokens.dockBounceDownload, false) }
    }
    property Item bubbleParent
    // The Dock window (its hoverX = pointer x, -1 when the pointer isn't over the Dock). The name bubble follows it
    // rather than this item's own MouseArea: containsMouse could stay stuck after the pointer left a layer surface
    // (fast exits, the other screen), which left stale bubbles over several icons at once.
    property var host: null
    // host.hoverX is the pointer's position along the Dock's axis (x for a bottom Dock, y for a side one)
    readonly property bool pointerOver: {
        if (!host || host.hoverX < 0) return false
        const p = it.mapToItem(null, 0, 0)
        void it.width   // re-check when magnification resizes the icon
        const a = it.vertical ? p.y : p.x, len = it.vertical ? it.height : it.width
        return host.hoverX >= a && host.hoverX < a + len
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
    onYChanged: if (bubble.visible) bubble.place()
    // an auto-hidden Dock slides the whole shelf in under the pointer: follow it
    Connections {
        target: it.host
        ignoreUnknownSignals: true
        function onShownTChanged() { if (bubble.visible) bubble.place() }
    }
    // launch / attention bounce: distance from the resting place, away from the screen edge
    property real lift: 0
    // A list of hops [height as a fraction of the icon size, rise ms], each up + down on a parabola, played one after
    // the other: attention = three shrinking hops, launch = the same hop again until the app has a window (or
    // dockBounceLaunchMaxMs). Asking again for hops already playing changes nothing; a different request (attention
    // while launching) takes over when the icon lands.
    property var hops: []
    property int hopIndex: 0
    property bool hopUntilRunning: false
    property bool hopFromHidden: false
    property double hopDeadline: 0
    readonly property var hopSpec: hopIndex < hops.length ? hops[hopIndex] : [0, 0]
    readonly property real hopLift: size * hopSpec[0]
        // A hidden Dock's icon hops all the way into view (and half, a quarter of the way after that)
        * (hopFromHidden && host && host.hideTravel > 0 ? host.hideTravel / (size * hops[0][0]) : 1)
    function bounce(specs, untilRunning) {
        if (hop.running && hops === specs && untilRunning) { hopDeadline = Date.now() + Tokens.dockBounceLaunchMaxMs; return }
        hopUntilRunning = untilRunning
        hopDeadline = Date.now() + Tokens.dockBounceLaunchMaxMs
        if (hop.running) { queued = specs; return }
        start(specs)
    }
    property var queued: null
    function start(specs) {
        queued = null
        hops = specs; hopIndex = 0
        hopFromHidden = !hopUntilRunning && !!host && host.autohide && !host.revealed
        hop.restart()
    }
    function nextHop() {
        if (queued) { start(queued); return }
        if (hopUntilRunning) {
            const left = hopDeadline - Date.now()   // more than the limit: the clock was set back
            if (!isRunning && left > 0 && left <= Tokens.dockBounceLaunchMaxMs) hop.restart()
            return
        }
        if (hopIndex + 1 < hops.length) { ++hopIndex; hop.restart() }
    }
    // a window of this app demands attention (WindowTracker.attentionAppIds)
    readonly property bool wantsAttention: running !== null && !!running.wlId
                                           && WindowTracker.attentionAppIds.indexOf(running.wlId) >= 0
    onWantsAttentionChanged: if (wantsAttention) bounce(Tokens.dockBounceAttention, false)

    Rectangle {   // an open stack's tile: a glass square with a chevron pointing down at it (refs stacks-*-open)
        visible: it.stackOpen
        x: it.size * 0.09; y: it.size * 0.09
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
        opacity: icon.opacity
        transform: Translate { x: it.outX * it.lift; y: it.outY * it.lift }
    }
    Item {   // minimized window: thumbnail + app badge
        id: winTile
        visible: it.window !== null
        width: it.size; height: it.size
        // the slot stays empty until the window has poured into it (shelf-genie, motion.genieMs)
        property bool arrived: false
        Timer {
            // the Dock knows since when the window is down here: tiles are rebuilt whenever another one comes or goes
            interval: it.window && it.host ? Math.max(1, Math.min(Tokens.genieDuration, it.host.slotOpenedAt(it.window.uuid) + Tokens.genieDuration - Date.now())) : 1
            running: it.window !== null
            triggeredOnStart: interval <= 1
            onTriggered: winTile.arrived = true
        }
        opacity: arrived ? icon.opacity : 0
        transform: Translate { x: it.outX * it.lift; y: it.outY * it.lift }
        readonly property real inset: it.size * Tokens.dockMinimizedThumbInset
        Image {
            id: thumb
            x: winTile.inset; y: winTile.inset
            width: parent.width - 2 * winTile.inset; height: width
            fillMode: Image.PreserveAspectFit
            asynchronous: false
            cache: false
            smooth: true; mipmap: true
            source: it.window ? "image://windowthumb/" + it.window.uuid + "?" + WindowThumbs.revision : ""
            sourceSize: Qt.size(Tokens.dockIconMax * 2, Tokens.dockIconMax * 2)
        }
        Rectangle {   // no thumbnail (yet): a plain window card in the glass colours
            visible: thumb.status !== Image.Ready || thumb.implicitWidth <= 1
            x: winTile.inset; y: winTile.inset + thumb.height * 0.12
            width: thumb.width; height: thumb.height * 0.76; radius: Tokens.windowRadius * it.size / Tokens.dockIconMax
            color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(1, 1, 1, 0.6)
            border.width: 1; border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.2) : Qt.rgba(0, 0, 0, 0.12)
        }
        AppIcon {
            name: it.app.icon
            size: it.size * Tokens.dockMinimizedBadge
            maxSize: it.maxSize * Tokens.dockMinimizedBadge
            x: parent.width - size; y: parent.height - size
        }
    }
    AppIcon {
        id: icon
        visible: !it.showPile && !it.stackOpen && it.window === null
        name: it.app.icon
        glass: true
        size: it.size
        maxSize: it.maxSize
        opacity: it.dragging ? 0 : 1   // the Dock draws a ghost while dragging
        // pressed: darkened, not see-through (macOS 27, SPEC-desktop-motion.md 7)
        layer.enabled: ma.pressed || extras.dropHover
        layer.effect: MultiEffect { colorizationColor: "black"; colorization: Tokens.dockPressDim }
        transform: Translate { x: it.outX * it.lift; y: it.outY * it.lift }
        Loader {   // the app draws its tile itself (Activity Monitor > View > Dock Icon)
            active: extras.picture !== ""
            anchors.fill: parent
            sourceComponent: Image { source: extras.picture; cache: false; smooth: true; mipmap: true }
        }
        SequentialAnimation {   // one hop; DockItem.nextHop() plays the next one
            id: hop
            MotionAnimation { target: it; property: "lift"; to: it.hopLift; duration: it.hopSpec[1]; curve: "ballisticUp" }
            MotionAnimation { target: it; property: "lift"; to: 0; duration: it.hopSpec[1]; curve: "ballisticDown" }
            onFinished: it.nextHop()
        }
    }
    DockExtras {   // badge, progress, dropped files
        id: extras
        item: it
        z: 1
        opacity: it.dragging ? 0 : 1
        transform: Translate { x: it.outX * it.lift; y: it.outY * it.lift }
    }
    Rectangle {   // running indicator (Settings > Desktop & Dock > Show indicators for open applications)
        visible: it.isRunning && ShellSettings.dockIndicators && it.window === null
        width: Tokens.dockRunningDot; height: width; radius: width / 2
        // between the icon and the screen edge
        x: it.edge === "left" ? -width - 2 : it.edge === "right" ? it.width + 2 : (it.width - width) / 2
        y: it.vertical ? (it.height - height) / 2 : it.height + 2
        color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.8) : Qt.rgba(0, 0, 0, 0.7)
    }

    // name bubble above the hovered icon (beside it on a side Dock)
    Rectangle {
        id: bubble
        parent: it.bubbleParent
        visible: (it.pointerOver && !(it.host && it.host.keyTile) || it.keyed) && !ma.pressed && !it.dragging && ShellState.openMenu !== "context"
        onVisibleChanged: if (visible) place()

        // mapToItem isn't reactive (and the compiler drops dependency-only operands), so place it when it appears
        property point at
        // the icon's outer edge centre (top centre on a bottom Dock)
        function place() {
            at = it.edge === "left" ? it.mapToItem(it.bubbleParent, it.width, it.height / 2)
               : it.edge === "right" ? it.mapToItem(it.bubbleParent, 0, it.height / 2)
               : it.mapToItem(it.bubbleParent, it.width / 2, 0)
        }
        x: it.edge === "left" ? at.x + 12 : it.edge === "right" ? at.x - width - 12
           : Math.max(2, Math.min(parent.width - width - 2, at.x - width / 2))
        y: it.vertical ? Math.max(2, Math.min(parent.height - height - 2, at.y - height / 2)) : at.y - height - 12
        width: name.width + 20
        height: 26
        radius: 8
        color: Tokens.dark ? Qt.rgba(0.16, 0.16, 0.17, 0.92) : Qt.rgba(0.97, 0.97, 0.97, 0.92)
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.10)
        Loader {   // no text (and its font, per Dock) until a name shows
            id: name
            anchors.centerIn: parent
            active: bubble.visible
            onLoaded: bubble.place()
            sourceComponent: Text { textFormat: Text.PlainText; text: it.window ? (it.window.title || it.app.name) : it.app.name
                                    font: Tokens.bodyFont; color: Tokens.labelPrimary; elide: Text.ElideRight
                                    width: Math.min(implicitWidth, 320) }
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        pressAndHoldInterval: 500
        property point pressAt
        onPressAndHold: if (!it.dragging && !menuHeld) { it.contextMenu(it); menuHeld = true }   // long-press = menu, as on macOS
        function wantsMenu(m) { return m.button === Qt.RightButton || (m.modifiers & Qt.ControlModifier) }
        property bool menuHeld: false   // its menu is open and the button still down: the pointer chooses in it
        function dragMenu(m, released) {
            const h = it.host, p = mapToItem(h.contentItem, m.x, m.y)
            ShellState.dragMenu(h.originX + p.x, h.originY + p.y, released)
        }
        onPressed: (m) => { pressAt = Qt.point(m.x, m.y); menuHeld = wantsMenu(m); if (menuHeld) it.contextMenu(it) }
        onPositionChanged: (m) => {
            if (pressed && menuHeld) { dragMenu(m, false); return }
            if (!pressed || !it.draggable || !(m.buttons & Qt.LeftButton)) return
            if (!it.dragging && Math.hypot(m.x - pressAt.x, m.y - pressAt.y) < 6) return
            it.dragging = true
            it.dragMoved(it, mapToItem(it.bubbleParent, m.x, m.y))
        }
        onReleased: (m) => { if (menuHeld) dragMenu(m, true); if (it.dragging) { it.dragging = false; it.dragEnded(it) } }
        onCanceled: if (it.dragging) { it.dragging = false; it.dragEnded(it) }
        onClicked: (m) => {
            if (it.dragging) return
            if (menuHeld) return   // the press opened it
            it.open(m.modifiers)
        }
    }
    Rectangle {   // the keyboard's focus ring
        visible: it.keyed
        anchors { fill: parent; margins: -Tokens.settingsFocusRing }
        radius: width * 0.24
        color: "transparent"
        border.width: Tokens.settingsFocusRing
        border.color: Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, Tokens.settingsFocusRingAlpha)
    }
    function open(modifiers) {
        const id = it.app.appId
        if (it.window) { WindowTracker.activateWindow(it.window.uuid); return }
        if (id === "apps") { ShellState.ToggleApps(); return }
        if (it.stack) { it.stackClicked(it); return }
        if (id === "trash") { ShellState.openTrash(); return }
        // 5.2: click launches, or activates and raises all the app's windows. Option-click also hides the app
        // you were in (Option-click on the front app hides it); Option-Cmd-click hides every other app.
        const prev = WindowTracker.activeAppId
        const opt = modifiers & Qt.AltModifier
        if (opt && it.running && it.running.wlId === prev) { WindowTracker.hideApp(prev); return }
        if (it.running && it.running.wlId && WindowTracker.activateApp(it.running.wlId)) {
            if (opt && (modifiers & Qt.MetaModifier)) WindowTracker.hideOthers(it.running.wlId)
            else if (opt && prev) WindowTracker.hideApp(prev)
            return
        }
        // Finder is always "running" (it owns the desktop) but may have no window: like macOS, open one.
        // Settings > Desktop & Dock > Animate opening applications
        if (AppsModel.launch(id) && ShellSettings.dockLaunchAnimation) it.bounce(Tokens.dockBounceLaunch, true)
    }
}
