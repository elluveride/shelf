import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// The green button's menu (macOS 15+): rest on the button or hold it. Move & Resize, Fill & Arrange, Full Screen,
// Move to <display>. shelf-glass says which window and where (GlassLink.tileMenuRequested) and does the tiling; the
// menu closes a moment after the pointer has left both the button and the menu.
Window {
    id: tm
    required property var screenFor   // name -> Screen
    width: Tokens.tileMenuCellWidth * 4 + 2 * Tokens.tileMenuPadding
    height: col.implicitHeight + 2 * Tokens.tileMenuPadding
    color: "transparent"
    title: "shelf-tilemenu"
    visible: false

    property string uuid
    property bool tileable: true
    property bool fullScreenable: true
    property int windows: 0          // others it can be arranged with
    property var otherScreens: []
    property bool open: false
    property bool overButton: false
    readonly property bool wanted: overButton || pointer.hovered
    onWantedChanged: wanted ? grace.stop() : grace.restart()
    Timer { id: grace; interval: Tokens.tileMenuGraceMs; onTriggered: if (!tm.wanted) tm.open = false }

    Component.onCompleted: {
        LayerShell.configure(tm, "shelf-tilemenu", ["top", "left"], -1, "overlay", "none")
        visible = Qt.binding(() => motion.shown)
    }
    PanelMotion {
        id: motion
        window: tm; target: panel; open: tm.open
        inRole: "menuIn"; outRole: tm.chosen ? "menuOut" : "menuDismiss"; outCurve: "ballisticUp"; scaleFrom: 1
        keyboard: ""
    }
    onVisibleChanged: if (visible) syncGlass()
    onHeightChanged: if (visible) syncGlass()
    function syncGlass() { LayerShell.setBlurRect(tm, 0, 0, width, height) }

    Connections {
        target: GlassLink
        function onTileMenuRequested(uuid, screen, x, y, tileable, fullScreenable, windows, otherScreens) {
            const s = tm.screenFor(screen)
            if (!s || ShellState.openMenu !== "") return
            tm.overButton = true
            // a surface can't change screens while it is mapped (LayerShell.configure)
            if (tm.visible && (tm.uuid !== uuid || tm.screen !== s)) { tm.open = false; return }
            tm.uuid = uuid
            tm.tileable = tileable; tm.fullScreenable = fullScreenable
            tm.windows = windows; tm.otherScreens = otherScreens
            tm.screen = s
            // hangs from the button: its left edge a little left of the light, inside the screen
            const left = Math.max(6, Math.min(x - Tokens.tileMenuPadding - Tokens.trafficLightDiameter, s.width - tm.width - 6))
            const below = y + Tokens.tileMenuGap
            const top = below + tm.height > s.height - 6 ? Math.max(6, y - Tokens.trafficLightDiameter - Tokens.tileMenuGap - tm.height) : below
            LayerShell.setMargins(tm, { left: Math.round(left), top: Math.round(top) })
            tm.open = true
        }
        function onTileMenuLeft(now) { tm.overButton = false; if (now) tm.open = false }
    }
    property bool chosen: false      // closing because a tile was chosen
    onOpenChanged: if (open) chosen = false
    function choose(action) { chosen = true; open = false; overButton = false; GlassLink.tileWindow(uuid, action) }

    readonly property var moveChoices: [
        { action: "left", tiles: [[0, 0, 0.5, 1]], name: qsTr("Left") }, { action: "right", tiles: [[0.5, 0, 0.5, 1]], name: qsTr("Right") },
        { action: "top", tiles: [[0, 0, 1, 0.5]], name: qsTr("Top") }, { action: "bottom", tiles: [[0, 0.5, 1, 0.5]], name: qsTr("Bottom") }]
    readonly property var arrangeChoices: [
        { action: "fill", tiles: [[0, 0, 1, 1]], name: qsTr("Fill"), needs: 0 },
        { action: "left-right", tiles: [[0, 0, 0.5, 1], [0.5, 0, 0.5, 1]], name: qsTr("Left & Right"), needs: 1 },
        { action: "left-quarters", tiles: [[0, 0, 0.5, 1], [0.5, 0, 0.5, 0.5], [0.5, 0.5, 0.5, 0.5]], name: qsTr("Left & Quarters"), needs: 2 },
        { action: "quarters", tiles: [[0, 0, 0.5, 0.5], [0.5, 0, 0.5, 0.5], [0, 0.5, 0.5, 0.5], [0.5, 0.5, 0.5, 0.5]], name: qsTr("Quarters"), needs: 2 }]

    component Header: Text {
        x: Tokens.tileMenuTextInset
        height: Tokens.tileMenuHeaderHeight
        verticalAlignment: Text.AlignVCenter
        font: Tokens.subheadlineStyleEmphasizedFont
        color: Tokens.glassSecondary
    }
    component Choices: Row {
        id: choices
        property var model: []
        Repeater {
            model: choices.model
            Rectangle {
                id: cell
                required property var modelData
                objectName: "tile-" + modelData.action
                enabled: tm.windows >= (modelData.needs || 0)
                width: Tokens.tileMenuCellWidth; height: Tokens.tileMenuCellHeight
                radius: Tokens.tileMenuCellRadius
                color: ma.containsMouse && enabled ? Tokens.accent : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name
                TileGlyph {
                    anchors.centerIn: parent
                    tiles: cell.modelData.tiles
                    ink: !cell.enabled ? Tokens.labelTertiary : ma.containsMouse ? "white" : Tokens.labelPrimary
                }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: tm.choose(cell.modelData.action) }
            }
        }
    }
    component Line: Item {
        width: col.width; height: Tokens.menuSeparatorHeight
        Rectangle { x: Tokens.tileMenuTextInset; width: parent.width - 2 * x; anchors.verticalCenter: parent.verticalCenter; height: 1; color: Tokens.separator }
    }
    component Item_: Rectangle {
        id: row
        property string text
        property string action
        width: col.width; height: Tokens.menuItemHeight
        radius: Tokens.menuHighlightRadius
        color: rowMa.containsMouse ? Tokens.accent : "transparent"
        Text {
            x: Tokens.tileMenuTextInset
            width: parent.width - 2 * x
            anchors.verticalCenter: parent.verticalCenter
            text: row.text; elide: Text.ElideRight
            font: Tokens.bodyFont
            color: rowMa.containsMouse ? "white" : Tokens.labelPrimary
        }
        MouseArea { id: rowMa; anchors.fill: parent; hoverEnabled: true; onClicked: tm.choose(row.action) }
    }

    Item {
        id: panel
        anchors.fill: parent
        HoverHandler { id: pointer }
        Rectangle {
            anchors { fill: parent; margins: -Tokens.menuRimWidth * 2 }
            radius: Tokens.tileMenuRadius + Tokens.menuRimWidth * 2
            color: "transparent"
            border.width: Tokens.menuRimWidth * 2; border.color: Tokens.menuOutline
        }
        Rectangle {
            anchors.fill: parent
            radius: Tokens.tileMenuRadius
            color: Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.menuVeil
        }
        GlassRim {
            anchors.fill: parent
            radius: Tokens.tileMenuRadius
            lightX: 0; lightY: -1
            rimWidth: Tokens.menuRimWidth * 2; glowWidth: 1
            base: 0.35; strength: 0.65; glow: 0
            color: Tokens.menuRim
        }
        Column {
            id: col
            x: Tokens.tileMenuPadding; y: Tokens.tileMenuPadding
            width: parent.width - 2 * Tokens.tileMenuPadding
            Header { visible: tm.tileable; text: qsTr("Move & Resize") }
            Choices { visible: tm.tileable; model: tm.moveChoices }
            Header { visible: tm.tileable; text: qsTr("Fill & Arrange") }
            Choices { visible: tm.tileable; model: tm.arrangeChoices }
            Line { visible: tm.tileable && (tm.fullScreenable || tm.otherScreens.length > 0) }
            Item_ { visible: tm.fullScreenable; objectName: "tile-fullscreen"; text: qsTr("Full Screen"); action: "fullscreen" }
            Repeater {
                model: tm.tileable ? tm.otherScreens : []
                Item_ { required property string modelData; text: qsTr("Move to %1").arg(modelData); action: "screen:" + modelData }
            }
        }
    }
}
