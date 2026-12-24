import QtQuick
import QtCore
import QtCore as Core
import org.kde.kwin
import org.kde.kwin as KWin
import org.kde.kwin.private.effects

// One screen of Mission Control: dimmed wallpaper, Spaces bar on top, the current Space's windows spread below.
FocusScope {
    id: view
    required property QtObject mc
    readonly property QtObject output: SceneView.screen   // attached; must be the unqualified form
    readonly property real t: mc.progress
    // this display's Space (Displays have separate Spaces: session kwinrc PerOutputVirtualDesktops)
    property QtObject desk: KWin.Workspace.currentDesktopForScreen(output)
    Connections {
        target: KWin.Workspace
        function onCurrentDesktopChanged() { view.desk = KWin.Workspace.currentDesktopForScreen(view.output) }
    }
    property int hovered: -1
    property int shownCount: 0   // windows laid out in the spread (the model also holds shelf-shell's surfaces)
    function recount() {
        let n = 0
        for (let i = 0; i < cells.count; ++i) { const c = cells.itemAt(i); if (c && c.shown) ++n }
        shownCount = n
    }
    // window being dragged to another Space, and the ghost's position
    property QtObject dragWindow: null
    property point dragPos
    function endDrag() {
        if (!dragWindow) return
        const p = bar.mapFromItem(view, dragPos.x, dragPos.y)
        let d = bar.desktopAt(p.x, p.y)
        if (!d && bar.overPlus(p.x, p.y)) d = bar.addSpace()   // dropped on "+": a new Space with that window
        if (d && dragWindow.desktops.indexOf(d) < 0) dragWindow.desktops = [d]
        dragWindow = null
        bar.hoverDesk = null
        bar.hoverPlus = false
    }
    focus: true

    // Follow Shelf's appearance (SPEC-dark.md 1: dark band + white labels in Dark, white frost + black labels in
    // Light). The shell keeps the choice in ~/.config/shelf/shell.conf [Appearance] mode (dark | light | auto); for
    // "auto" it applies ShelfDark/ShelfLight as the KDE colour scheme, so read kdeglobals then. Views are created
    // each time Mission Control opens, so a fresh read per open tracks changes.
    readonly property url configDir: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation)
    Core.Settings { id: shellConf; location: view.configDir + "/shelf/shell.conf"; category: "Appearance"; property string mode: "dark" }
    Core.Settings { id: kdeGlobals; location: view.configDir + "/kdeglobals"; category: "General" }
    property bool dark: true
    Component.onCompleted: dark = shellConf.mode === "light" ? false
                                : shellConf.mode === "auto" ? String(kdeGlobals.value("ColorScheme", "ShelfDark")).indexOf("Light") < 0
                                : true
    MCTokens { id: tk; dark: view.dark }

    Keys.onEscapePressed: mc.close()
    Keys.onReturnPressed: choose()
    Keys.onEnterPressed: choose()
    Keys.onLeftPressed: step(-1, 0)
    Keys.onRightPressed: step(1, 0)
    Keys.onUpPressed: step(0, -1)
    Keys.onDownPressed: step(0, 1)
    function choose() {
        const c = view.hoveredMinimized ? null : cells.itemAt(view.hovered)
        mc.close(view.hoveredMinimized || (c ? c.window : null))
    }
    property QtObject hoveredMinimized: null   // App Exposé's bottom row
    // The arrow keys select the nearest window in that direction (the minimized ones below included); the first press
    // selects the front window
    function step(dx, dy) {
        const all = []
        for (let i = 0; i < cells.count; ++i) {
            const c = cells.itemAt(i)
            if (c && c.shown && c.contentItem) all.push({ index: i, window: null, order: c.window.stackingOrder,
                x: expo.x + c.contentItem.x + c.contentItem.width / 2, y: expo.y + c.contentItem.y + c.contentItem.height / 2 })
        }
        for (let i = 0; i < minimizedRow.children.length; ++i) {
            const c = minimizedRow.children[i]
            if (c.window && c.visible) all.push({ index: -1, window: c.window, order: -1, x: minimizedRow.x + c.x + c.width / 2, y: minimizedRow.y + c.y + c.height / 2 })
        }
        const now = all.find((a) => view.hoveredMinimized ? a.window === view.hoveredMinimized : a.index >= 0 && a.index === view.hovered)
        let best = null, least = Infinity
        for (const a of all) {
            if (!now) { if (-a.order < least) { least = -a.order; best = a } continue }
            const ahead = (a.x - now.x) * dx + (a.y - now.y) * dy, aside = Math.abs((a.x - now.x) * dy) + Math.abs((a.y - now.y) * dx)
            if (a !== now && ahead > 1 && ahead + 2 * aside < least) { least = ahead + 2 * aside; best = a }
        }
        if (!best) return
        view.hovered = best.index
        view.hoveredMinimized = best.window
    }

    // Shelf's wallpaper is a shelf-shell layer surface, not a Plasma wallpaper (DesktopBackground would be black);
    // the shell publishes the current file at ~/.cache/shelf/lock-wallpaper.
    Rectangle { anchors.fill: parent; color: "#1c1c1e" }
    // Decoded ahead of time by main.qml's wallpaper preloads (same url/size/fill = a pixmap-cache hit), so the first
    // frame of an open already has it; loading it per open showed a dark grey background for ~2 frames.
    WallpaperImage {
        anchors.fill: parent
        ready: mc.wallpaperReady
        fresh: mc.wallpaper
        sourceSize: Qt.size(width, height)
    }
    // Golden Gate doesn't dim the wallpaper (ref 08)
    MouseArea { anchors.fill: parent; onClicked: mc.close() }   // click on the background = back to the desktop

    SpacesBar {
        id: bar
        mc: view.mc
        tk: tk
        output: view.output
        current: view.desk
        dragging: view.dragWindow !== null
        screenW: view.width
        screenH: view.height
        visible: mc.mode === "all"
        opacity: Math.max(0.004, view.t)   // never 0: built with the first frames, while it is still above the screen, not in the first one that moves
        y: -height * (1 - view.t)                    // slides down from the top edge
    }


    // The menu bar and what lies on the desktop (widgets, icons) fade with the way there and back. Without this they were
    // gone in the first frame and popped up again after the last one.
    Repeater {
        model: KWin.WindowModel {}
        delegate: KWin.WindowThumbnail {
            id: shellSurface
            required property QtObject window
            property string part: ""
            Component.onCompleted: if (window.resourceClass === "shelf-shell" && window.output === view.output) {
                const g = view.output.geometry
                if (window.layer === 0 && window.height >= g.height) part = "desktop"
                else if (window.layer === 3 && window.height < g.height / 4 && window.width >= g.width && Math.abs(window.y - g.y) < 2) part = "bar"
            }
            visible: part !== "" && opacity > 0
            opacity: part === "bar" ? Math.max(0, 1 - 2 * view.t) : 1 - view.t
            wId: part !== "" ? window.internalId : ""
            x: window.x - (window.output ? window.output.geometry.x : 0)
            y: window.y - (window.output ? window.output.geometry.y : 0)
            width: window.width
            height: window.height
            z: part === "bar" ? 4000 : 0
        }
    }

    // The Dock stays on screen in Mission Control (ref 08): show shelf-shell's live Dock surface in place.
    Repeater {
        model: KWin.WindowModel {}
        delegate: KWin.WindowThumbnail {
            required property QtObject window
            // layer-shell surfaces carry no caption: the Dock is shelf-shell's top-layer surface on the bottom edge.
            // LayerShellV1Window::layer has no NOTIFY (KWin warns about bindings on it) and never changes: read once.
            property bool topLayer: false
            Component.onCompleted: topLayer = window.resourceClass === "shelf-shell" && window.layer === 3
            visible: topLayer && window.height < view.height / 2
                     && Math.abs(window.y + window.height - (window.output ? window.output.geometry.y + window.output.geometry.height : view.height)) < 40
            wId: window.internalId
            x: window.x - (window.output ? window.output.geometry.x : 0)
            y: window.y - (window.output ? window.output.geometry.y : 0)
            width: window.width
            height: window.height
            z: 5000
        }
    }

    Rectangle {   // empty Space: a light capsule even in Dark (SPEC-dark.md 1)
        visible: mc.mode === "all" && view.shownCount === 0
        opacity: view.t
        x: expo.x + (expo.width - width) / 2
        y: expo.y + (expo.height - height) / 2
        width: Math.max(tk.emptyPillWidth, emptyText.implicitWidth + tk.emptyPillHeight)
        height: tk.emptyPillHeight
        radius: height / 2
        color: tk.emptyPill
        Text {
            id: emptyText
            anchors.centerIn: parent
            text: "No Available Windows"
            color: tk.emptyPillText
            font.pixelSize: tk.emptyPillTextSize
        }
    }

    KWin.WindowThumbnail {   // drag ghost
        visible: view.dragWindow !== null
        z: 10000
        wId: view.dragWindow ? view.dragWindow.internalId : ""
        width: view.dragWindow ? Math.min(240, view.dragWindow.width * 0.25) : 0
        height: view.dragWindow ? width * view.dragWindow.height / Math.max(1, view.dragWindow.width) : 0
        x: view.dragPos.x - width / 2
        y: view.dragPos.y - height / 2
        opacity: 0.9
    }

    // App Exposé: the app's minimized windows, small, in a row under the others
    Row {
        id: minimizedRow
        readonly property int count: { let n = 0; for (let i = 0; i < children.length; ++i) if (children[i].window && children[i].visible) ++n; return n }
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - height - 110
        height: tk.minimizedHeight
        spacing: 24
        opacity: view.t
        Repeater {
            model: KWin.WindowFilterModel {
                windowModel: KWin.WindowModel {}
                screenName: view.output.name
                windowType: KWin.WindowFilterModel.Normal | KWin.WindowFilterModel.Dialog
            }
            delegate: Item {
                id: small
                required property QtObject window
                visible: mc.mode === "app" && window.minimized && !window.skipSwitcher && window.resourceClass === mc.activeClass
                height: tk.minimizedHeight
                width: window.height > 0 ? Math.min(2.4 * height, height * window.width / window.height) : 0
                KWin.WindowThumbnail { anchors.fill: parent; wId: small.visible ? small.window.internalId : "" }
                Rectangle {
                    anchors { fill: parent; margins: -4 }
                    radius: 8
                    color: "transparent"
                    border.width: 3
                    border.color: "#0a84ff"
                    visible: view.hoveredMinimized === small.window && view.t > 0.9
                }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: view.t > 0.5
                    onEntered: { view.hoveredMinimized = small.window; view.hovered = -1 }
                    onExited: if (view.hoveredMinimized === small.window) view.hoveredMinimized = null
                    onClicked: mc.close(small.window)
                }
            }
        }
    }

    ExpoLayout {
        id: expo
        x: 48
        y: mc.mode === "all" ? bar.height + 30 : 48
        width: parent.width - 96
        height: parent.height - y - 110 - (minimizedRow.count > 0 ? minimizedRow.height + 26 : 0)   // the Dock stays visible below (ref 08)
        placementMode: width >= height ? ExpoLayout.Rows : ExpoLayout.Columns
        maxScale: 1
        Repeater {
            id: cells
            onItemAdded: Qt.callLater(view.recount)
            onItemRemoved: Qt.callLater(view.recount)
            model: KWin.WindowFilterModel {
                windowModel: KWin.WindowModel {}
                desktop: view.desk
                screenName: view.output.name
                windowType: KWin.WindowFilterModel.Normal | KWin.WindowFilterModel.Dialog
                minimizedWindows: false
            }
            delegate: ExpoCell {
                id: cell
                required property QtObject window
                required property int index
                // skipSwitcher: shelf-shell's own layer surfaces (menu bar, Dock, desktop) and other helpers
                readonly property bool candidate: !window.skipSwitcher
                readonly property bool shown: candidate && (mc.mode !== "app" || window.resourceClass === mc.activeClass)
                layout: expo
                shouldLayout: shown
                onShownChanged: Qt.callLater(view.recount)
                partialActivationFactor: view.t
                naturalX: window && window.output ? window.x - window.output.geometry.x - expo.x : 0   // null while a delegate is torn down
                naturalY: window && window.output ? window.y - window.output.geometry.y - expo.y : 0
                naturalWidth: window.width
                naturalHeight: window.height
                persistentKey: window.internalId
                bottomMargin: 26                  // room for the title pill

                contentItem: Item {
                    parent: expo
                    visible: cell.candidate && (cell.shown || view.t < 1)
                    opacity: (cell.shown ? 1 : 1 - view.t) * (view.dragWindow === cell.window ? 0.35 : 1)
                    z: cell.window.stackingOrder
                    KWin.WindowThumbnail {
                        id: thumb
                        anchors.fill: parent
                        wId: cell.window.internalId
                    }
                    Rectangle {   // hover ring (accent), macOS draws it just outside the window
                        anchors { fill: parent; margins: -4 }
                        radius: 14
                        color: "transparent"
                        border.width: 3
                        border.color: "#0a84ff"
                        visible: view.hovered === cell.index && view.t > 0.9
                    }
                    Rectangle {   // title pill under the hovered window
                        visible: view.hovered === cell.index && view.t > 0.9
                        anchors { top: parent.bottom; topMargin: 8; horizontalCenter: parent.horizontalCenter }
                        width: Math.min(parent.width + 40, title.implicitWidth + 20)
                        height: 22
                        radius: 11
                        color: Qt.rgba(0.12, 0.12, 0.13, 0.82)
                        Text {
                            id: title
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, parent.width - 20)
                            elide: Text.ElideRight
                            text: cell.window.caption
                            color: "white"
                            font.pixelSize: 12
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: view.t > 0.5 && cell.shown
                        property point pressAt
                        onEntered: { view.hovered = cell.index; view.hoveredMinimized = null }
                        onExited: if (view.hovered === cell.index) view.hovered = -1
                        onPressed: (m) => pressAt = Qt.point(m.x, m.y)
                        onPositionChanged: (m) => {
                            if (!pressed) return
                            if (!view.dragWindow && Math.hypot(m.x - pressAt.x, m.y - pressAt.y) > 8) view.dragWindow = cell.window
                            if (view.dragWindow) {
                                view.dragPos = mapToItem(view, m.x, m.y)
                                const p = bar.mapFromItem(view, view.dragPos.x, view.dragPos.y)
                                bar.hoverDesk = bar.desktopAt(p.x, p.y)
                                bar.hoverPlus = !bar.hoverDesk && bar.overPlus(p.x, p.y)
                            }
                        }
                        onReleased: if (view.dragWindow) view.endDrag()
                        onClicked: if (!view.dragWindow) mc.close(cell.window)
                    }
                }
            }
        }
    }
}
