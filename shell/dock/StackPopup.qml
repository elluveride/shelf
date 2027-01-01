import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// An open Dock stack (IDEA.md 5.2): Fan, Grid or List, opening from its tile. A full-screen overlay so clicks
// outside close it; Grid and List panels are glass tiles ("shelf-stack" is a tiled glass scope).
Window {
    id: pop
    property bool live: true   // OnDemand: complete and allowed to open
    property var stacks: ({})                       // stack id -> FolderStack
    readonly property FolderStack wanted: live && ShellState.openStack !== "" ? (stacks[ShellState.openStack] || null) : null
    // the stack on screen: follows `wanted`, but stays through the close animation (t back to 0)
    property FolderStack stack: null
    // Side Docks (Settings > Desktop & Dock > Position): no Fan (it rises from a bottom Dock), the panels open beside
    // the tile instead of above it; the anchor is then the tile's outer edge centre.
    readonly property string dockEdge: ShellSettings.dockPosition
    readonly property bool side: dockEdge !== "bottom"
    readonly property string view: !stack ? "" : side && stack.effectiveView === "fan" ? "grid" : stack.effectiveView
    // the tile's top centre in this surface's coordinates (it covers the whole screen)
    readonly property point anchor: Qt.point(ShellState.stackAnchor.x, ShellState.stackAnchor.y)
    property real t: 0                               // open progress 0..1 (fan; list: there or not)
    property real fade: 0                            // the grid: a popover, it grows out of its tail (motion.$popover)
    property real zoom: Tokens.popoverScaleFrom
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-stack"
    visible: false
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft   // the grid and the list; the fan bends the same way everywhere

    Component.onCompleted: {
        // exclusive zone -1: cover the whole screen (ignore the menu bar's and Dock's zones), so anchor coords = screen coords
        LayerShell.configure(pop, "shelf-stack", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => pop.stack !== null)
    }
    onWantedChanged: {
        if (!shellWindowed) {   // clicks and keys go through while it closes
            LayerShell.setInputRect(pop, wanted ? 0 : -1, wanted ? 0 : -1, wanted ? 0 : 1, wanted ? 0 : 1)   // 0x0 = whole surface
            LayerShell.setKeyboard(pop, wanted ? "exclusive" : "none")
        }
        if (!wanted) { openAnim.stop(); closeAnim.restart(); return }
        closeAnim.stop()
        const fresh = stack !== wanted
        stack = wanted
        if (fresh || fade <= 0) zoom = Tokens.popoverScaleFrom
        if (fresh) { t = 0; fade = 0; stack.reload() }
        openAnim.restart()
        keys.forceActiveFocus()
        Qt.callLater(syncBlur)
    }
    // The fan rises out of the tile with the spring and sinks back quickly; the grid is a popover, the list a menu
    readonly property bool menuLike: view === "list"
    ParallelAnimation {
        id: openAnim
        MotionAnimation { target: pop; property: "t"; from: Tokens.reduceMotion ? 1 : pop.t; to: 1; role: pop.menuLike ? "menuIn" : "panel" }
        MotionAnimation { target: pop; property: "fade"; to: 1; role: "popoverFade"; curve: "easeInOut" }
        MotionAnimation { target: pop; property: "zoom"; to: 1; role: "popoverGrow"; curve: "popoverGrow" }
    }
    ParallelAnimation {
        id: closeAnim
        MotionAnimation { target: pop; property: "t"; to: 0; role: pop.menuLike ? "menuDismiss" : pop.view === "grid" ? "popoverOut" : "dismiss"; curve: "easeOut" }
        MotionAnimation { target: pop; property: "fade"; to: 0; role: "popoverOut"; curve: "ballisticDown" }
        MotionAnimation { target: pop; property: "zoom"; to: Tokens.popoverScaleOut; role: "popoverOut"; curve: "ballisticDown" }
        onFinished: if (!pop.wanted) pop.stack = null
    }
    Connections { target: LayerShell; function onPopupsMoving() { if (!pop.wanted) { closeAnim.stop(); pop.t = 0; pop.fade = 0; pop.stack = null } } }
    // the Grid/List glass (compositor-side) fades and zooms with its panel
    onTChanged: Qt.callLater(pushGlass)
    onFadeChanged: Qt.callLater(pushGlass)
    onZoomChanged: Qt.callLater(pushGlass)
    function pushGlass() {
        if (view === "grid") LayerShell.setGlassMotion(pop, fade, zoom, grid.x + grid.tip.x, grid.y + grid.tip.y, true)
        else if (view === "list") LayerShell.setGlassMotion(pop, t, 1)
    }
    onViewChanged: Qt.callLater(syncBlur)

    function syncBlur() {
        const r = []
        if (pop.view === "grid" && grid.visible) r.push(Qt.rect(grid.x, grid.y, grid.width, grid.height))   // tail: tint only
        if (pop.view === "list" && list.visible) r.push(Qt.rect(list.x, list.y, list.width, list.height))
        LayerShell.setBlurRects(pop, r)
    }
    function openItem(row) { pop.stack.open(row); ShellState.closeStack() }
    function openFolder() { pop.stack.openFolder(); ShellState.closeStack() }
    // the panel sits above the tile, centred on it, kept on screen
    function panelX(w) {
        if (side) return dockEdge === "left" ? pop.anchor.x + gap : pop.anchor.x - w - gap
        return Math.max(8, Math.min(pop.width - w - 8, pop.anchor.x - w / 2))
    }
    // side Docks: centred on the tile, kept below the menu bar and on screen
    function panelY(h) { return Math.max(Tokens.menuBarHeight + 8, Math.min(pop.height - h - 8, pop.anchor.y - h / 2)) }
    readonly property real gap: 10

    MouseArea { anchors.fill: parent; onPressed: ShellState.closeStack() }
    Item { id: keys; focus: true; Keys.onEscapePressed: ShellState.closeStack() }

    // ---------------------------------------------------------------- Fan
    // (ref stacks-gg-fan-crop) A column rising from the tile, curving right as it climbs, each item tilted a bit more;
    // the first item in the sort order sits nearest the Dock. Names sit in light glass capsules to the left. The top
    // is a round glass button labelled "Open in Finder", or "N More in Finder" when the folder doesn't fit.
    Item {
        id: fan
        anchors.fill: parent
        visible: pop.view === "fan"
        readonly property real pitch: Tokens.stackFanPitch
        readonly property real thumb: Tokens.stackFanThumb
        // rows that fit, keeping one for the button; the fan stops well short of the menu bar (8 items on an
        // 881 pt screen in ref stacks-gg-dock-stack-open)
        readonly property int fits: Math.max(1, Math.floor((pop.anchor.y - Tokens.menuBarHeight - Tokens.stackFanTopReserve) / pitch) - 1)
        readonly property int n: pop.stack ? Math.min(pop.stack.count, fits) : 0
        readonly property int more: pop.stack ? pop.stack.count - n : 0
        function dx(i) { return Tokens.stackFanCurve * i * i }                    // GG: +44 pt over 8 rows
        function tilt(i) { return Tokens.stackFanTiltStart + Tokens.stackFanTiltStep * i }
        Repeater {
            model: pop.stack && fan.visible ? fan.n + 1 : 0
            delegate: Item {
                id: frow
                required property int index
                readonly property bool isButton: index === fan.n               // the top row
                readonly property var entry: isButton ? ({}) : pop.stack.get(index)
                width: fan.thumb; height: fan.thumb
                // rows spring out of the tile along the arc
                x: pop.anchor.x - width / 2 + fan.dx(index) * pop.t
                y: pop.anchor.y - Tokens.dockPadding - Tokens.stackFanBaseLift - (index + 1) * fan.pitch * pop.t + (fan.pitch - height) / 2
                opacity: Math.min(1, pop.t * 1.6)
                rotation: fan.tilt(index) * pop.t
                transformOrigin: Item.Left
                FileIcon {
                    visible: !frow.isButton
                    size: fan.thumb
                    url: frow.entry.url || ""
                    iconName: frow.entry.iconName || ""; fileName: frow.entry.name || ""
                    isImage: !!frow.entry.isImage
                    scale: fma.containsMouse ? 1.08 : 1
                    Behavior on scale { MotionAnimation { role: "popover"; curve: "easeOut" } }
                }
                Rectangle {   // "Open in Finder" / "N More in Finder": a round glass button with a curved arrow
                    visible: frow.isButton
                    anchors.centerIn: parent
                    width: Tokens.stackButtonSize * 0.82; height: width; radius: width / 2
                    color: Qt.rgba(1, 1, 1, fma.containsMouse ? 0.92 : 0.8)
                    border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.9)
                    SFSymbol { anchors.centerIn: parent; name: "arrowshape.turn.up.right.fill"; pointSize: 17; color: Qt.rgba(0.25, 0.25, 0.27, 1) }
                }
                Rectangle {   // the name capsule, right-aligned against the icon
                    anchors { right: parent.left; rightMargin: Tokens.stackLabelGap; verticalCenter: parent.verticalCenter }
                    width: Math.min(300, lbl.implicitWidth + 20); height: Tokens.stackLabelHeight; radius: height / 2
                    color: fma.containsMouse ? Tokens.accent : Qt.rgba(0.96, 0.96, 0.97, 0.78)
                    border.width: 0.5; border.color: Qt.rgba(1, 1, 1, 0.6)
                    Text {
                        id: lbl
                        anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: frow.isButton ? (fan.more > 0 ? fan.more + " More in Finder" : "Open in Finder") : (frow.entry.name || "")
                        elide: Text.ElideMiddle
                        font: Tokens.bodyFont
                        color: fma.containsMouse ? "white" : Qt.rgba(0, 0, 0, 0.85)
                    }
                }
                MouseArea {
                    id: fma
                    anchors { fill: parent; leftMargin: -310 }
                    hoverEnabled: true
                    onClicked: frow.isButton ? pop.openFolder() : pop.openItem(frow.index)
                }
            }
        }
    }

    // ---------------------------------------------------------------- Grid
    // (ref stacks-tahoe-grid-dark) One glass panel above the Dock with a tail pointing at the tile: the folder name
    // centred on top, 128 pt cells with 80 pt icons and one-line middle-truncated names, scrolling past
    // gridMaxRows; "Open in Finder" is the last cell.
    Item {
        id: grid
        LayoutMirroring.enabled: pop.mirrored
        LayoutMirroring.childrenInherit: true
        visible: pop.view === "grid"
        readonly property bool isTile: true
        readonly property real cell: Tokens.stackGridCell
        readonly property int items: pop.stack ? pop.stack.count + 1 : 1          // + "Open in Finder"
        readonly property int cols: Math.max(2, Math.min(Tokens.stackGridMaxCols, Math.ceil(Math.sqrt(items * 1.4))))
        readonly property int rows: Math.ceil(items / cols)
        readonly property real bottomY: pop.anchor.y - Tokens.dockPadding - Tokens.stackGapAboveDock
        width: cols * cell + 24
        height: Math.min((pop.side ? pop.height : bottomY) - Tokens.menuBarHeight - 16, 40 + Math.min(rows, Tokens.stackGridMaxRows) * cell + 12)
        x: pop.panelX(width)
        y: pop.side ? pop.panelY(height) : bottomY - height
        opacity: pop.fade
        // the tip of the tail (beside a side Dock, which has none: the edge next to the tile)
        readonly property point tip: pop.side ? Qt.point(pop.dockEdge === "left" ? 0 : width, Math.max(0, Math.min(height, pop.anchor.y - y)))
                                              : Qt.point(gtail.tipX, height + Tokens.stackTailHeight)
        transform: Scale { origin.x: grid.tip.x; origin.y: grid.tip.y; xScale: pop.zoom; yScale: pop.zoom }
        onXChanged: Qt.callLater(pop.syncBlur)
        onYChanged: Qt.callLater(pop.syncBlur)
        onHeightChanged: Qt.callLater(pop.syncBlur)
        Capsule { id: gpanel; anchors.fill: parent; radius: Tokens.stackGridRadius }
        Canvas {   // the tail, in the panel's tint, pointing down at the tile
            id: gtail
            visible: !pop.side
            readonly property real tipX: Math.max(Tokens.stackGridRadius, Math.min(grid.width - Tokens.stackGridRadius, pop.anchor.x - grid.x))
            x: tipX - Tokens.stackTailWidth / 2; y: grid.height - 0.5
            width: Tokens.stackTailWidth; height: Tokens.stackTailHeight
            onPaint: {
                const g = getContext("2d"); g.reset()
                g.fillStyle = Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Math.min(0.94, Tokens.glassTint.a + 0.25))
                g.beginPath(); g.moveTo(0, 0); g.lineTo(width, 0); g.lineTo(width / 2, height); g.closePath(); g.fill()
            }
            Connections { target: Tokens; function onDarkChanged() { gtail.requestPaint() } }
        }
        MouseArea { anchors.fill: parent }   // clicks inside don't close
        Text {
            id: gtitle
            anchors { top: parent.top; topMargin: 13; horizontalCenter: parent.horizontalCenter }
            text: pop.stack ? pop.stack.title : ""
            font: Tokens.bodyFont
            color: Tokens.glassSecondary
        }
        GridView {
            id: gv
            Scroller { of: gv }
            anchors { top: parent.top; topMargin: 40; left: parent.left; leftMargin: 12; right: parent.right; rightMargin: 12
                      bottom: parent.bottom; bottomMargin: 12 }
            clip: true
            cellWidth: grid.cell; cellHeight: grid.cell
            model: grid.visible ? pop.stack : null
            boundsBehavior: Flickable.StopAtBounds
            footer: Item {
                // "Open in Finder" takes the next cell after the last item
                readonly property int col: pop.stack ? pop.stack.count % grid.cols : 0
                width: gv.width; height: col === 0 ? grid.cell : 0
                Item {
                    x: (pop.mirrored ? grid.cols - 1 - parent.col : parent.col) * grid.cell; y: parent.col === 0 ? 0 : -grid.cell
                    width: grid.cell; height: grid.cell
                    Rectangle { anchors { fill: parent; margins: 4 } radius: 12; color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.06); visible: oma.containsMouse }
                    Rectangle {
                        y: 14; anchors.horizontalCenter: parent.horizontalCenter
                        width: Tokens.stackGridIcon * 0.6; height: width; radius: width / 2
                        color: "transparent"; border.width: 2; border.color: Tokens.labelSecondary
                        SFSymbol { anchors.centerIn: parent; name: "arrow.up.forward"; pointSize: 20; color: Tokens.labelSecondary }
                    }
                    Text {
                        anchors { bottom: parent.bottom; bottomMargin: 18; horizontalCenter: parent.horizontalCenter }
                        text: "Open in Finder"; font: Tokens.caption1StyleFont; color: Tokens.labelPrimary
                    }
                    MouseArea { id: oma; anchors.fill: parent; hoverEnabled: true; onClicked: pop.openFolder() }
                }
            }
            delegate: Item {
                id: gcell
                required property int index
                required property string name
                required property url url
                required property string iconName
                required property bool isImage
                width: grid.cell; height: grid.cell
                Rectangle { anchors { fill: parent; margins: 4 } radius: 12; color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.06); visible: gma.containsMouse }
                FileIcon { y: 8; anchors.horizontalCenter: parent.horizontalCenter; size: Tokens.stackGridIcon; url: gcell.url; iconName: gcell.iconName; fileName: gcell.name; isImage: gcell.isImage }
                Text {
                    anchors { bottom: parent.bottom; bottomMargin: 14; left: parent.left; right: parent.right; leftMargin: 6; rightMargin: 6 }
                    horizontalAlignment: Text.AlignHCenter
                    text: gcell.name
                    elide: Text.ElideMiddle
                    font: Tokens.caption1StyleFont
                    color: Tokens.labelPrimary
                }
                MouseArea { id: gma; anchors.fill: parent; hoverEnabled: true; onClicked: pop.openItem(gcell.index) }
            }
        }
    }

    // ---------------------------------------------------------------- List
    // A menu-like glass panel: small icon + name per row, "Open in Finder" at the bottom.
    Capsule {
        id: list
        LayoutMirroring.enabled: pop.mirrored
        LayoutMirroring.childrenInherit: true
        readonly property bool isTile: true
        visible: pop.view === "list"
        radius: Tokens.menuRadius
        width: 280
        height: Math.min((pop.side ? pop.height : pop.anchor.y) - Tokens.menuBarHeight - 40, (pop.stack ? pop.stack.count : 0) * 24 + 10 + 34)
        x: pop.panelX(width)
        y: pop.side ? pop.panelY(height) : pop.anchor.y - Tokens.dockPadding - Tokens.stackGapAboveDock - height
        opacity: pop.t
        onXChanged: Qt.callLater(pop.syncBlur)
        onYChanged: Qt.callLater(pop.syncBlur)
        onHeightChanged: Qt.callLater(pop.syncBlur)
        MouseArea { anchors.fill: parent }
        ListView {
            id: lv
            Scroller { of: lv }
            anchors { fill: parent; margins: 5; bottomMargin: 39 }
            clip: true
            model: list.visible ? pop.stack : null
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item {
                id: lrow
                required property int index
                required property string name
                required property url url
                required property string iconName
                required property bool isImage
                required property bool isDir
                width: lv.width; height: 24
                Rectangle { anchors.fill: parent; radius: 5; color: Tokens.accent; visible: lma.containsMouse }
                FileIcon { anchors.left: parent.left; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter; size: 18; url: lrow.url; iconName: lrow.iconName; fileName: lrow.name; isImage: lrow.isImage }
                Text {
                    anchors { left: parent.left; leftMargin: 34; right: parent.right; rightMargin: 22; verticalCenter: parent.verticalCenter }
                    text: lrow.name; elide: Text.ElideMiddle
                    font: Tokens.bodyFont
                    color: lma.containsMouse ? "white" : Tokens.labelPrimary
                }
                Text {
                    visible: lrow.isDir
                    anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    text: "\u203A"; font: Tokens.title3StyleFont
                    color: lma.containsMouse ? "white" : Tokens.glassSecondary
                }
                MouseArea { id: lma; anchors.fill: parent; hoverEnabled: true; onClicked: pop.openItem(lrow.index) }
            }
        }
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 34; leftMargin: 12; rightMargin: 12 } height: 1; color: Tokens.separator }
        Item {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 5 }
            height: 24
            Rectangle { anchors.fill: parent; radius: 5; color: Tokens.accent; visible: lfma.containsMouse }
            Text { anchors { left: parent.left; leftMargin: 34; verticalCenter: parent.verticalCenter }
                   text: "Open in Finder"; font: Tokens.bodyFont; color: lfma.containsMouse ? "white" : Tokens.labelPrimary }
            MouseArea { id: lfma; anchors.fill: parent; hoverEnabled: true; onClicked: pop.openFolder() }
        }
    }
}
