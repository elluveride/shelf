import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Widgets.js" as W

// Wallpaper + desktop widgets (IDEA.md 5.9). Background layer, behind everything.
// Widgets come from WidgetsModel and sit on a grid (SPEC-widgets.md): 16 pt from the left, 18 pt under the
// menu bar, pitch small + gap. Drag one to move it (snaps on release); Control-click for sizes / Remove.
// While editing (gallery open) the wallpaper dims a little and every widget shows its Remove badge.
Window {
    id: desk
    property url wallpaper
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    // A Wallpaper Engine wallpaper plays on a surface below (LiveWallpaper): this one is see-through then, and one layer up.
    // Set at creation only (Main.qml makes the desktops anew): a window can't get an alpha channel later.
    property bool clear: false
    color: clear ? "transparent" : "#30302e"
    title: "shelf-desktop"
    visible: false
    // widgets live on the primary screen only (one layout)
    readonly property bool primary: !screen || !Qt.application.screens.length || screen.name === MainScreen.name
    readonly property real pitch: Tokens.widgetsSmall + Tokens.widgetsGap
    readonly property real originX: Tokens.widgetsMargin
    readonly property real originY: Tokens.menuBarHeight + Tokens.widgetsTop
    Component.onCompleted: {
        // on-demand keyboard: a click on the desktop takes focus from the active window, like clicking the
        // desktop on macOS makes Finder frontmost (WindowTracker.focusDesktop: menu bar = Finder, full-colour widgets)
        // Only once it is up: KWin gives the keyboard to a surface that appears ready for it, so a monitor that was
        // plugged in or woke up took it away from the app someone was typing in.
        LayerShell.configure(desk, "shelf-desktop", ["top", "bottom", "left", "right"], -1, clear ? "bottom" : "background", "none")
        visible = true
        if (ShellState.demo && primary) Weather.useDemoData()   // --demo screenshots: a recorded forecast
    }
    property bool takesKeys: false
    onFrameSwapped: if (!takesKeys) {
        takesKeys = true
        LayerShell.setKeyboard(desk, "ondemand")
        desk.update()   // it counts from the next frame on, and a desktop where nothing moves has none
    }
    Binding {
        when: desk.primary
        target: WidgetsModel; property: "gridColumns"
        value: Math.floor((desk.width - 2 * Tokens.widgetsMargin + Tokens.widgetsGap) / desk.pitch)
    }
    Binding {
        when: desk.primary
        target: WidgetsModel; property: "gridRows"
        value: Math.floor((desk.height - desk.originY - Tokens.widgetsBottomReserve + Tokens.widgetsGap) / desk.pitch)
    }
    function cellAt(px, py) {   // nearest grid cell of a widget's top-left corner
        return Qt.point(Math.max(0, Math.round((px - originX) / pitch)), Math.max(0, Math.round((py - originY) / pitch)))
    }

    // the login splash stays until the picture is there (main.cpp)
    readonly property bool wallpaperReady: wp.status !== Image.Loading
    Image {
        id: wp
        anchors.fill: parent
        source: !desk.clear && desk.wallpaper.toString() !== "" ? "image://wallpaper/" + encodeURIComponent(desk.wallpaper.toString()) : ""
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(desk.width * Screen.devicePixelRatio, desk.height * Screen.devicePixelRatio)
        asynchronous: true
    }
    Rectangle {   // edit-mode dimming
        anchors.fill: parent
        color: Tokens.widgetEditDim
        opacity: WidgetsModel.editing ? 1 : 0
        Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeInOut" } }
    }
    MouseArea {
        id: wall
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property point from
        // a drag on the wallpaper: the selection rectangle over the desktop's icons
        onPositionChanged: (m) => {
            if (m.buttons & Qt.RightButton) ShellState.dragMenu(m.x, m.y, false)
            if (!(m.buttons & Qt.LeftButton) || !iconsLayer.active) return
            band.x = Math.min(from.x, m.x); band.y = Math.min(from.y, m.y)
            band.width = Math.abs(m.x - from.x); band.height = Math.abs(m.y - from.y)
            band.visible = band.width > 3 || band.height > 3
            if (band.visible) iconsLayer.item.selectBand(Qt.rect(band.x, band.y, band.width, band.height))
        }
        property bool endedRename: false
        onReleased: (m) => {
            if (m.button === Qt.RightButton) { ShellState.dragMenu(m.x, m.y, true); return }
            const dragged = band.visible
            band.visible = false
            // Click wallpaper to reveal desktop: windows move out of the way; another click brings them back. On release
            // and not after a drag, or drawing a selection on the revealed desktop would bring the windows back over it
            if (m.button === Qt.LeftButton && !dragged && !endedRename && !endedEditing && ShellSettings.clickWallpaperReveal === "always")
                ShellState.setDesktopRevealed(!ShellState.desktopRevealed)
        }
        property bool endedEditing: false
        onCanceled: band.visible = false
        onPressed: (mouse) => {
            from = Qt.point(mouse.x, mouse.y)
            endedRename = iconsLayer.active && iconsLayer.item.renaming !== ""
            endedEditing = WidgetsModel.editing
            if (iconsLayer.active) { iconsLayer.item.clear(); iconsLayer.item.forceActiveFocus() }
            if (mouse.button === Qt.RightButton) {
                ShellState.openContextMenu(W.desktopItems(iconsLayer.active ? iconsLayer.item.sortBy : ""), mouse.x, mouse.y, false)
                return
            }
            ShellState.CloseAll()
            WindowTracker.focusDesktop()
            if (WidgetsModel.editing) WidgetsModel.editing = false   // click the wallpaper = Done
        }
    }

    // ---- ~/Desktop (Settings > Desktop & Dock > Show items: On Desktop)
    property var widgetRects: []
    property bool widgetsRead: false
    function readWidgetRects() {
        const out = []
        for (let i = 0; i < widgetRep.count; ++i) {
            const w = widgetRep.itemAt(i)
            if (w && w.place === "desktop") out.push(Qt.rect(w.x, w.y, w.width, w.height))
        }
        widgetRects = out
        widgetsRead = true
    }
    Connections {
        target: WidgetsModel
        enabled: desk.primary
        function onDataChanged() { Qt.callLater(desk.readWidgetRects) }
        function onRowsInserted() { Qt.callLater(desk.readWidgetRects) }
        function onRowsRemoved() { Qt.callLater(desk.readWidgetRects) }
        function onModelReset() { Qt.callLater(desk.readWidgetRects) }
    }
    onWidthChanged: Qt.callLater(readWidgetRects)
    Loader {
        id: iconsLayer
        anchors.fill: parent
        active: desk.primary && ShellSettings.desktopItems
        focus: true
        sourceComponent: DesktopIcons { blocked: desk.widgetRects; ready: desk.widgetsRead }
        onLoaded: Qt.callLater(desk.readWidgetRects)
    }
    DropArea {   // a screen without the icons takes files for ~/Desktop as well
        anchors.fill: parent
        enabled: !iconsLayer.active
        onEntered: (d) => d.accepted = d.hasUrls && DesktopFiles.canBring(DesktopFiles.dropUrls(d.urls, d.getDataAsString("application/x-shelf-files")))
        onDropped: (d) => {
            DesktopFiles.bring(DesktopFiles.dropUrls(d.urls, d.getDataAsString("application/x-shelf-files")), DesktopFiles.dropCopies(d.proposedAction, d.formats))
            d.accept(Qt.CopyAction)
        }
    }
    Rectangle {
        id: band
        visible: false
        color: Tokens.desktopIconsBand
        border.width: 1; border.color: Tokens.desktopIconsBandRim
    }

    Rectangle {   // where a dragged widget will land
        id: dropTarget
        visible: false
        opacity: visible ? 1 : 0
        radius: Tokens.widgetRadius
        color: Tokens.widgetDropTarget
        Behavior on x { enabled: dropTarget.visible; MotionAnimation { role: "popover"; curve: "easeOut" } }
        Behavior on y { enabled: dropTarget.visible; MotionAnimation { role: "popover"; curve: "easeOut" } }
    }

    Repeater {
        id: widgetRep
        model: desk.primary ? WidgetsModel : 0
        delegate: Item {
            id: d
            required property int uid
            required property string kind
            required property string size
            required property string place
            required property int col
            required property int row
            required property var config
            visible: place === "desktop"
            x: desk.originX + col * desk.pitch
            y: desk.originY + row * desk.pitch
            z: drag.active || settle.running ? 2 : 1
            width: card.width; height: card.height
            // no model change mid-drag: slide with a Translate, commit on release, then let the card glide from
            // where it was dropped into its new cell (skill pitfall; no jump on release)
            transform: Translate { id: shift }
            ParallelAnimation {
                id: settle
                MotionAnimation { target: shift; property: "x"; to: 0; role: "panel" }
                MotionAnimation { target: shift; property: "y"; to: 0; role: "panel" }
            }
            function openEditor() { WidgetsModel.configure(d.uid, d.x, d.y) }
            // added while editing: zooms in from appearScaleFrom with the spring; removed: shrinks and fades, then
            // the model drops it (Reduce motion: instant)
            property real gone: 0
            opacity: d.appear * (1 - gone)
            property real appear: 1
            scale: (Tokens.appearScaleFrom + (1 - Tokens.appearScaleFrom) * appear) * (1 - 0.15 * gone)
            Component.onCompleted: if (WidgetsModel.editing && !Tokens.reduceMotion) { appear = 0; appearAnim.restart() }
            MotionAnimation { id: appearAnim; target: d; property: "appear"; to: 1; role: "appear"; curve: "spring" }
            MotionAnimation { id: removeAnim; target: d; property: "gone"; to: 1; role: "dismiss"; curve: "easeIn"
                              onFinished: WidgetsModel.remove(d.uid) }
            Connections { target: WidgetsModel; function onRemoveRequested(uid) { if (uid === d.uid && d.visible) d.removeAnimated() } }
            function removeAnimated() { if (Tokens.reduceMotion) WidgetsModel.remove(d.uid); else removeAnim.restart() }
            WidgetCard {
                id: card
                kind: d.kind; size: d.size; uid: d.uid; config: d.config
                wallpaper: desk.wallpaper
                screenSize: Qt.size(desk.width, desk.height)
                screenPos: Qt.point(d.x, d.y)
                editing: WidgetsModel.editing
                atRest: d.visible && !drag.active && !settle.running && !appearAnim.running && !removeAnim.running && scale === 1
                // macOS "Dim widgets on desktop: Automatically": monochrome while an app window is active
                // (activeAppId is "" while the desktop has focus, WindowTracker.desktopFocused)
                dimmed: WindowTracker.activeAppId !== "" && !WidgetsModel.editing && WidgetsModel.configuring !== d.uid
                scale: drag.active ? Tokens.widgetsDragScale : 1
                Behavior on scale { MotionAnimation { role: "popover"; curve: "easeOut" } }
                onRemoveClicked: d.removeAnimated()
            }
            DragHandler {
                id: drag
                target: null
                acceptedButtons: Qt.LeftButton
                onActiveChanged: {
                    if (active) { settle.stop(); WindowTracker.focusDesktop(); return }
                    const fromX = d.x + shift.x, fromY = d.y + shift.y
                    const c = desk.cellAt(fromX, fromY)
                    dropTarget.visible = false
                    WidgetsModel.move(d.uid, c.x, c.y)   // d.x / d.y follow the model synchronously
                    shift.x = fromX - d.x; shift.y = fromY - d.y
                    settle.restart()
                }
                onTranslationChanged: {
                    if (!active) return
                    shift.x = translation.x; shift.y = translation.y
                    const c = desk.cellAt(d.x + shift.x, d.y + shift.y)
                    const free = WidgetsModel.freeSpot(W.cols(d.size), W.rows(d.size), c.x, c.y, d.uid)
                    if (free.x < 0) { dropTarget.visible = false; return }
                    dropTarget.x = desk.originX + free.x * desk.pitch; dropTarget.y = desk.originY + free.y * desk.pitch
                    dropTarget.width = card.width; dropTarget.height = card.height
                    dropTarget.visible = true
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: (pt) => ShellState.openContextMenu(
                    W.contextItems(d.uid, d.size, WidgetsModel.sizesFor(d.kind), "desktop",
                                   W.editName(WidgetsModel.kinds(), d.kind), Qt.point(d.x, d.y)),
                    d.x + pt.position.x, d.y + pt.position.y, false)
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onTapped: {
                    ShellState.CloseAll()
                    WindowTracker.focusDesktop()
                    // Shelf has no Notes / Weather / Clock app to open: a click edits the note or the cities, or sets
                    // up Weather; Now Playing brings its player forward, or opens Music
                    if (WidgetsModel.editing) return
                    if (d.kind === "notes" || d.kind === "worldclock" || (d.kind === "weather" && !Weather.hasLocation))
                        d.openEditor()
                    else if (d.kind === "nowplaying") Media.open()
                }
            }
        }
    }
}
