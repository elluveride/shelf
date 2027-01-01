import QtQuick
import QtQuick.Window
import QtQuick.Controls
import ShelfKit
import ShelfShell
import "../desktop/Widgets.js" as W

// Notification Center (IDEA.md 5.6): opened from the clock. Golden Gate style: no panel, floating glass cards on the
// right: notifications (newest first), then widgets. One tiled "shelf-nc" surface; click outside closes.
Window {
    id: nc
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-nc"
    visible: false
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft   // the system's language is written right to left
    LayoutMirroring.enabled: mirrored
    LayoutMirroring.childrenInherit: true
    readonly property real restX: mirrored ? Tokens.notificationCenterColumnRight : width - flick.width - Tokens.notificationCenterColumnRight
    readonly property real offX: mirrored ? -flick.width : width   // off the edge the clock is at
    property url wallpaper

    Component.onCompleted: {
        syncWidgets()
        LayerShell.configure(nc, "shelf-nc", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => ShellState.notificationCenterOpen || slideOut.running)
    }
    // macOS: slides in from the right screen edge with the spring and back out when closed (the glass cards follow
    // through their blur rects, synced per frame). Clicks/keys pass through while it slides out.
    Connections {
        target: ShellState
        function onNotificationCenterOpenChanged() {
            const open = ShellState.notificationCenterOpen
            if (!shellWindowed) {
                LayerShell.setInputRect(nc, open ? 0 : -1, open ? 0 : -1, open ? 0 : 1, open ? 0 : 1)   // 0x0 = whole surface
                LayerShell.setKeyboard(nc, open ? "exclusive" : "none")
            }
            if (open) { slideOut.stop(); if (nc.visible) { slide.from = flick.x; slide.restart(); keys.forceActiveFocus() } }
            else { slide.stop(); if (!Tokens.reduceMotion) slideOut.restart() }   // Reduce motion: just goes
        }
    }
    FirstFrame { id: slideStart; window: nc; onReady: if (slide.paused) slide.resume() }   // the clock starts once the surface is there
    Connections { target: LayerShell; function onPopupsMoving() { if (!ShellState.notificationCenterOpen) slideOut.complete() } }
    // headers and small buttons stand on whatever is behind: on the wallpaper as they are, over a window on glass
    property bool overWindow: false
    onVisibleChanged: {
        if (visible) overWindow = WindowTracker.windowUnder(Qt.rect((screen ? screen.virtualX : 0) + (mirrored ? 0 : nc.width - Tokens.bannerWidth), (screen ? screen.virtualY : 0) + Tokens.menuBarHeight,
                                                                    Tokens.bannerWidth, nc.height))
        if (visible) { keys.forceActiveFocus(); slide.from = Tokens.reduceMotion ? slide.to : nc.offX; slide.restart(); if (!Tokens.reduceMotion) { slide.pause(); slideStart.wait() } Qt.callLater(syncBlur) }
        else {
            // stacks start collapsed again next time (macOS)
            NotificationsModel.collapseAll()
            if (WidgetsModel.editing && WidgetsModel.editPlace === "nc") WidgetsModel.editing = false
        }
    }
    // Editing NC widgets: the gallery sheet takes the keyboard and the clicks outside the NC column.
    // The Edit "<Widget>" sheet (WidgetEditor) needs the keyboard the same way.
    readonly property bool editingHere: ((WidgetsModel.editing && WidgetsModel.editPlace === "nc") || WidgetsModel.configuring >= 0) && visible
    onEditingHereChanged: {
        if (shellWindowed) return
        LayerShell.setKeyboard(nc, editingHere ? "none" : "exclusive")
        if (editingHere) LayerShell.setInputRect(nc, flick.x, 0, flick.width, nc.height)
        else LayerShell.setInputRect(nc, 0, 0, nc.width, nc.height)
    }
    // drag-to-reorder of NC widgets (SPEC-widgets: "NC: drag up/down to reorder"): the card slides with a Translate
    // while dragged and WidgetsModel.reorder runs once on release (never change the model mid-drag)
    property bool reordering: false
    function reorderTarget(card, dx, dy) {
        const cx = card.x + card.width / 2 + dx, cy = card.y + card.height / 2 + dy
        let best = card.index, bestD = Infinity
        for (let i = 0; i < ncWidgetRep.count; ++i) {
            const it = ncWidgetRep.itemAt(i)
            if (!it) continue
            if (cx >= it.x && cx <= it.x + it.width && cy >= it.y && cy <= it.y + it.height) return i
            const d = Math.hypot(it.x + it.width / 2 - cx, it.y + it.height / 2 - cy)
            if (d < bestD) { bestD = d; best = i }
        }
        return best
    }
    // The widgets as a model that changes in place (uid = identity), so a card that stays keeps its delegate and the
    // others can glide to their new places; ncWidgets() itself is a fresh list on every change.
    ListModel { id: ncList }
    function syncWidgets() {
        const want = WidgetsModel.ncWidgets()
        for (let i = ncList.count - 1; i >= 0; --i)
            if (!want.some((w) => w.uid === ncList.get(i).wuid)) ncList.remove(i)
        for (let i = 0; i < want.length; ++i) {
            const w = want[i]
            const row = { wuid: w.uid, wkind: w.kind, wsize: w.size, wconfig: JSON.stringify(w.config || {}) }
            let at = i
            while (at < ncList.count && ncList.get(at).wuid !== w.uid) ++at
            if (at >= ncList.count) { ncList.insert(i, row); continue }
            if (at !== i) ncList.move(at, i, 1)
            const old = ncList.get(i)
            if (old.wkind !== row.wkind || old.wsize !== row.wsize || old.wconfig !== row.wconfig) ncList.set(i, row)
        }
    }
    Connections { target: WidgetsModel; function onChanged() { nc.syncWidgets() } }
    // Clear All (macOS): every group slides out to the right while the column closes up, then the model clears
    property real clearing: 0
    onClearingChanged: Qt.callLater(syncBlur)
    function clearAllAnimated() {
        if (Tokens.reduceMotion) { NotificationsModel.clearAll(); return }
        for (const rep of [firstGroup, otherGroups])
            for (let i = 0; i < rep.count; ++i) if (rep.itemAt(i)) rep.itemAt(i).clearOut(false)
        clearAnim.restart()
    }
    MotionAnimation {
        id: clearAnim; target: nc; property: "clearing"; from: 0; to: 1; role: "notificationClear"; curve: "easeInOut"
        onFinished: { NotificationsModel.clearAll(); nc.clearing = 0 }
    }
    function syncBlur() {
        const rects = []
        const walk = (item) => {
            for (let i = 0; i < item.children.length; ++i) {
                const c = item.children[i]
                if (!c.visible) continue
                if (c.isTile && c.height > 0) {
                    // mapped as a rect so scaled/translated tiles (stacks gathering, cleared cards) keep their glass
                    // under them
                    const r = c.mapToItem(nc.contentItem, 0, 0, c.width, c.height)
                    const top = Math.max(0, r.y), bottom = Math.min(nc.height, r.y + r.height)
                    if (bottom > top) rects.push(Qt.rect(r.x, top, r.width, bottom - top))
                } else {
                    walk(c)
                }
            }
        }
        walk(column)
        LayerShell.setBlurRects(nc, rects)
    }

    MouseArea { anchors.fill: parent; onPressed: ShellState.notificationCenterOpen = false }
    Item { id: keys; focus: true; Keys.onEscapePressed: ShellState.notificationCenterOpen = false }

    Flickable {
        id: flick
        Scroller { of: flick; bars: false }
        x: nc.restX   // cards end 16pt from the screen edge (ref 09)
        y: Tokens.notificationCenterTopGap - 6
        width: Tokens.bannerWidth + 16
        height: nc.height - y
        contentHeight: column.height + 20
        clip: false
        boundsBehavior: Flickable.DragOverBounds
        interactive: !nc.reordering     // a widget drag must not scroll the column
        onContentYChanged: nc.syncBlur()
        MotionAnimation on x { id: slide; running: false; from: Tokens.reduceMotion ? to : nc.offX; to: nc.restX; role: "notificationSlide"; curve: "notificationSlide" }
        MotionAnimation { id: slideOut; target: flick; property: "x"; to: nc.offX; role: "notificationSlide"; curve: "notificationSlide" }
        onXChanged: nc.syncBlur()

        Column {
            id: column
            x: nc.mirrored ? 6 : 10; y: 16                 // first card 18pt below the menu bar (ref 09)
            spacing: 8
            onHeightChanged: Qt.callLater(nc.syncBlur)

            // Golden Gate order (ref 09): the newest app's notifications (a stack when it has several) on top, then the
            // "Notification Center" header with its clear-all button, then the other apps' groups, then widgets.
            // Grouped by app, newest group first (NotificationsModel.groups).
            Repeater {
                id: firstGroup
                model: NotificationsModel.groups.slice(0, 1)
                NotificationGroup { overWindow: nc.overWindow; required property var modelData; group: modelData; onMoved: Qt.callLater(nc.syncBlur) }
            }
            Item {   // ref 09: from the stack's last edge to the next card 44 pt
                width: Tokens.bannerWidth
                // Clear All: the header fades and its room (and the column spacing after it) closes with the cards
                height: nc.clearing > 0 ? (Tokens.notificationCenterHeaderHeight + column.spacing) * (1 - nc.clearing) - column.spacing
                                        : Tokens.notificationCenterHeaderHeight
                opacity: 1 - nc.clearing
                visible: NotificationsModel.count > 0
                HeaderText {
                    onGlass: nc.overWindow
                    anchors { left: parent.left; leftMargin: nc.overWindow ? Tokens.notificationCenterClearPadding : 1; verticalCenter: parent.verticalCenter
                              verticalCenterOffset: Tokens.notificationCenterHeaderOffset }
                    text: qsTr("Notification Center")
                    // ref 09: SF Pro Text Semibold 18, fitted
                    font.family: Tokens.notificationHeaderFont.family
                    font.pixelSize: Tokens.notificationHeaderFont.pixelSize
                    font.letterSpacing: Tokens.notificationHeaderFont.letterSpacing
                }
                ClearButton {   // clear all: ⊗, "Clear All" while hovered
                    objectName: "clearAll"
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter
                              verticalCenterOffset: Tokens.notificationCenterHeaderOffset }
                    isTile: nc.overWindow
                    onClicked: nc.clearAllAnimated()
                    onWidthChanged: Qt.callLater(nc.syncBlur)
                }
            }
            Repeater {
                id: otherGroups
                model: NotificationsModel.groups.slice(1)
                NotificationGroup { overWindow: nc.overWindow; required property var modelData; group: modelData; onMoved: Qt.callLater(nc.syncBlur) }
            }
            Item { width: 1; height: 8 }
            // Widgets from WidgetsModel in NC order: smalls pair up, medium/large take the full 344 pt width.
            // What stays glides to its new place when a widget is added, removed or reordered, and the room below
            // follows (Edit Widgets moves up with it).
            Item {
                width: Tokens.bannerWidth
                height: widgetFlow.height
                Behavior on height { enabled: nc.visible && !slide.running; MotionAnimation { role: "panel" } }
            Flow {
                id: widgetFlow
                width: Tokens.bannerWidth
                spacing: Tokens.widgetsGap
                move: Transition { enabled: nc.visible && !slide.running; MotionAnimation { properties: "x,y"; role: "panel" } }
                Repeater {
                    id: ncWidgetRep
                    model: ncList
                    WidgetCard {
                        id: ncCard
                        required property int wuid
                        required property string wkind
                        required property string wsize
                        required property string wconfig
                        required property int index
                        kind: wkind; size: wsize
                        uid: wuid; config: JSON.parse(wconfig)
                        LayoutMirroring.enabled: false   // like the desktop's: a widget's picture isn't mirrored
                        LayoutMirroring.childrenInherit: true
                        // removed / added: like the desktop's widgets (Desktop.qml)
                        property real gone: 0
                        property real appear: 1
                        opacity: appear * (1 - gone)
                        Component.onCompleted: if (nc.visible && WidgetsModel.editing && !Tokens.reduceMotion) { appear = 0; appearAnim.restart() }
                        MotionAnimation { id: appearAnim; target: ncCard; property: "appear"; to: 1; role: "appear" }
                        MotionAnimation { id: removeAnim; target: ncCard; property: "gone"; to: 1; role: "dismiss"; curve: "easeIn"
                                          onFinished: WidgetsModel.remove(ncCard.wuid) }
                        z: reorderDrag.active ? 2 : 1
                        scale: reorderDrag.active ? Tokens.widgetsDragScale : 1
                        Behavior on scale { MotionAnimation { role: "popover"; curve: "easeOut" } }
                        transform: [
                            Scale {
                                origin.x: ncCard.width / 2; origin.y: ncCard.height / 2
                                xScale: (Tokens.appearScaleFrom + (1 - Tokens.appearScaleFrom) * ncCard.appear) * (1 - 0.15 * ncCard.gone)
                                yScale: xScale
                            },
                            Translate { id: reorderShift }
                        ]
                        ParallelAnimation {   // dropped: glides from the pointer into its (new) place
                            id: settle
                            MotionAnimation { target: reorderShift; property: "x"; to: 0; role: "panel" }
                            MotionAnimation { target: reorderShift; property: "y"; to: 0; role: "panel" }
                        }
                        DragHandler {
                            id: reorderDrag
                            target: null
                            acceptedButtons: Qt.LeftButton
                            grabPermissions: PointerHandler.CanTakeOverFromAnything
                            onActiveChanged: {
                                nc.reordering = active
                                if (active) { settle.stop(); return }
                                const to = nc.reorderTarget(ncCard, reorderShift.x, reorderShift.y)
                                settle.restart()
                                if (to !== ncCard.index) WidgetsModel.reorder(ncCard.wuid, to)
                                Qt.callLater(nc.syncBlur)
                            }
                            onTranslationChanged: if (active) { reorderShift.x = translation.x; reorderShift.y = translation.y }
                        }
                        wallpaper: nc.wallpaper
                        screenSize: Qt.size(nc.width, nc.height)
                        // a wallpaper tint for where the card sits (NC opens at the right edge; position is static)
                        screenPos: Qt.point(nc.width - Tokens.bannerWidth - 17 + x, Tokens.menuBarHeight + 200 + y)
                        editing: WidgetsModel.editing
                        onRemoveClicked: removeAnimated()
                        function removeAnimated() { if (Tokens.reduceMotion) WidgetsModel.remove(wuid); else if (!removeAnim.running) removeAnim.restart() }
                        Connections { target: WidgetsModel; function onRemoveRequested(uid) { if (uid === ncCard.wuid) ncCard.removeAnimated() } }
                        TapHandler {
                            enabled: ncCard.wkind === "nowplaying" && !WidgetsModel.editing
                            onTapped: { Media.open(); ShellState.notificationCenterOpen = false }
                        }
                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: (pt) => {
                                const p = parent.mapToItem(nc.contentItem, pt.position.x, pt.position.y)
                                const at = ncCard.mapToItem(nc.contentItem, 0, 0)
                                ShellState.openContextMenu(W.contextItems(ncCard.wuid, ncCard.wsize,
                                    WidgetsModel.sizesFor(ncCard.wkind), "nc", W.editName(WidgetsModel.kinds(), ncCard.wkind),
                                    Qt.point(at.x, at.y + Tokens.menuBarHeight)), p.x, p.y + Tokens.menuBarHeight, false, true)
                            }
                        }
                    }
                }
            }
            }
            Item {   // "Edit Widgets" capsule centred under the widgets (ref 09)
                width: Tokens.bannerWidth
                height: Tokens.widgetsNcButtonHeight + Tokens.widgetsNcButtonGap
                Rectangle {
                    readonly property bool isTile: nc.overWindow   // glass of its own over a window
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
                    width: Math.max(Tokens.widgetsNcButtonWidth, editLabel.implicitWidth + 2 * Tokens.widgetsNcButtonHeight / 2)
                    height: Tokens.widgetsNcButtonHeight; radius: height / 2
                    color: Tokens.widgetNcButton
                    opacity: editHover.hovered ? 1 : 0.9
                    Text {
                        id: editLabel
                        anchors.centerIn: parent
                        text: WidgetsModel.editing && WidgetsModel.editPlace === "nc" ? "Done" : "Edit Widgets"
                        font: Tokens.notificationButtonFont
                        color: Tokens.widgetNcButtonInk
                    }
                    HoverHandler { id: editHover }
                    TapHandler {
                        onTapped: {
                            if (WidgetsModel.editing && WidgetsModel.editPlace === "nc") WidgetsModel.editing = false
                            else WidgetsModel.openEditor("nc")
                        }
                    }
                }
            }
        }
    }
}
