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
    color: "#30302e"
    title: "shelf-desktop"
    visible: false
    // widgets live on the primary screen only (one layout)
    readonly property bool primary: !screen || !Qt.application.screens.length || screen.name === Qt.application.screens[0].name
    readonly property real pitch: Tokens.widgetsSmall + Tokens.widgetsGap
    readonly property real originX: Tokens.widgetsMargin
    readonly property real originY: Tokens.menuBarHeight + Tokens.widgetsTop
    Component.onCompleted: {
        LayerShell.configure(desk, "shelf-desktop", ["top", "bottom", "left", "right"], -1, "background", "none")
        visible = true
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

    Image {
        id: wp
        anchors.fill: parent
        source: desk.wallpaper
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(desk.width * Screen.devicePixelRatio, desk.height * Screen.devicePixelRatio)
        asynchronous: true
    }
    Rectangle {   // edit-mode dimming
        anchors.fill: parent
        color: Tokens.widgetEditDim
        opacity: WidgetsModel.editing ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Tokens.popoverDuration * 2 } }
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) {
                ShellState.openContextMenu(W.desktopItems(), mouse.x, mouse.y, false)
                return
            }
            ShellState.CloseAll()
            if (WidgetsModel.editing) WidgetsModel.editing = false   // click the wallpaper = Done
        }
    }

    Rectangle {   // where a dragged widget will land
        id: dropTarget
        visible: false
        radius: Tokens.widgetRadius
        color: Tokens.widgetDropTarget
    }

    Repeater {
        model: desk.primary ? WidgetsModel : 0
        delegate: Item {
            id: d
            required property int uid
            required property string kind
            required property string size
            required property string place
            required property int col
            required property int row
            visible: place === "desktop"
            x: desk.originX + col * desk.pitch
            y: desk.originY + row * desk.pitch
            z: drag.active ? 2 : 1
            width: card.width; height: card.height
            // no model change mid-drag: slide with a Translate, commit on release (skill pitfall)
            transform: Translate { id: shift }
            WidgetCard {
                id: card
                kind: d.kind; size: d.size
                wallpaper: desk.wallpaper
                screenSize: Qt.size(desk.width, desk.height)
                screenPos: Qt.point(d.x, d.y)
                editing: WidgetsModel.editing
                // macOS "Dim widgets on desktop: Automatically": monochrome while an app window is active
                dimmed: WindowTracker.activeAppId !== "" && !WidgetsModel.editing
                scale: drag.active ? Tokens.widgetsDragScale : 1
                Behavior on scale { NumberAnimation { duration: Tokens.popoverDuration } }
                onRemoveClicked: WidgetsModel.remove(d.uid)
            }
            DragHandler {
                id: drag
                target: null
                acceptedButtons: Qt.LeftButton
                onTranslationChanged: {
                    shift.x = translation.x; shift.y = translation.y
                    const c = desk.cellAt(d.x + shift.x, d.y + shift.y)
                    const free = WidgetsModel.freeSpot(W.cols(d.size), W.rows(d.size), c.x, c.y, d.uid)
                    if (free.x < 0) { dropTarget.visible = false; return }
                    dropTarget.x = desk.originX + free.x * desk.pitch; dropTarget.y = desk.originY + free.y * desk.pitch
                    dropTarget.width = card.width; dropTarget.height = card.height
                    dropTarget.visible = true
                }
                onActiveChanged: if (!active) {
                    const c = desk.cellAt(d.x + shift.x, d.y + shift.y)
                    dropTarget.visible = false
                    shift.x = 0; shift.y = 0
                    WidgetsModel.move(d.uid, c.x, c.y)
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: (pt) => ShellState.openContextMenu(W.contextItems(d.uid, d.size, WidgetsModel.sizesFor(d.kind), "desktop"),
                                                            d.x + pt.position.x, d.y + pt.position.y, false)
            }
            TapHandler { acceptedButtons: Qt.LeftButton; onTapped: ShellState.CloseAll() }
        }
    }
}
