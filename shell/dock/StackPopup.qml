import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// An open Dock stack (IDEA.md 5.2): Fan, Grid or List, opening from its tile. A full-screen overlay so clicks
// outside close it; Grid and List panels are glass tiles ("shelf-stack" is a tiled glass scope).
Window {
    id: pop
    property var stacks: ({})                       // stack id -> FolderStack
    readonly property FolderStack stack: ShellState.openStack !== "" ? (stacks[ShellState.openStack] || null) : null
    readonly property string view: stack ? stack.effectiveView : ""
    // the tile's top centre in this surface's coordinates (it covers the whole screen)
    readonly property point anchor: Qt.point(ShellState.stackAnchor.x, ShellState.stackAnchor.y)
    property real t: 0                               // open progress 0..1
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-stack"
    visible: false

    Component.onCompleted: {
        // exclusive zone -1: cover the whole screen (ignore the menu bar's and Dock's zones), so anchor coords = screen coords
        LayerShell.configure(pop, "shelf-stack", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => pop.stack !== null)
    }
    onStackChanged: {
        if (!stack) { t = 0; return }
        stack.reload()
        openAnim.restart()
        keys.forceActiveFocus()
        Qt.callLater(syncBlur)
    }
    NumberAnimation { id: openAnim; target: pop; property: "t"; from: 0; to: 1; duration: 260; easing.type: Easing.OutCubic }
    onViewChanged: Qt.callLater(syncBlur)

    function syncBlur() {
        const r = []
        if (pop.view === "grid" && grid.visible) r.push(Qt.rect(grid.x, grid.y, grid.width, grid.height))
        if (pop.view === "list" && list.visible) r.push(Qt.rect(list.x, list.y, list.width, list.height))
        LayerShell.setBlurRects(pop, r)
    }
    function openItem(row) { pop.stack.open(row); ShellState.closeStack() }
    function openFolder() { pop.stack.openFolder(); ShellState.closeStack() }
    // the panel sits above the tile, centred on it, kept on screen
    function panelX(w) { return Math.max(8, Math.min(pop.width - w - 8, pop.anchor.x - w / 2)) }
    readonly property real gap: 10

    MouseArea { anchors.fill: parent; onPressed: ShellState.closeStack() }
    Item { id: keys; focus: true; Keys.onEscapePressed: ShellState.closeStack() }

    // ---------------------------------------------------------------- Fan
    // Items rise from the tile in a gentle arc curving right, newest nearest the Dock, names on the left in
    // dark labels; the top is "Open in Finder", or "n More in Finder" when the folder doesn't fit.
    Item {
        id: fan
        anchors.fill: parent
        visible: pop.view === "fan"
        readonly property real icon: 52
        readonly property real rowH: 58
        readonly property int fits: Math.max(1, Math.floor((pop.anchor.y - Tokens.menuBarHeight - 20) / rowH) - 1)
        readonly property int n: pop.stack ? Math.min(pop.stack.count, fits, pop.stack.fanLimit) : 0
        readonly property int more: pop.stack ? pop.stack.count - n : 0
        function dx(i) { const f = i / Math.max(1, pop.stack.fanLimit); return 130 * f * f }
        function rowY(i) { return pop.anchor.y - pop.gap - (i + 1) * rowH * pop.t }
        Repeater {
            model: pop.stack && fan.visible ? fan.n + 1 : 0
            delegate: Item {
                id: frow
                required property int index
                readonly property bool isFinder: index === fan.n            // the top row
                readonly property var entry: isFinder ? ({}) : pop.stack.get(index)
                x: pop.anchor.x - fan.icon / 2 + fan.dx(index) * pop.t
                y: fan.rowY(index)
                width: fan.icon; height: fan.icon
                opacity: pop.t
                rotation: fan.dx(index) * 0.06 * pop.t                          // icons tilt with the arc
                FileIcon {
                    visible: !frow.isFinder
                    size: fan.icon
                    url: frow.entry.url || ""
                    iconName: frow.entry.iconName || ""; fileName: frow.entry.name || ""
                    isImage: !!frow.entry.isImage
                    scale: fma.containsMouse ? 1.06 : 1
                }
                Rectangle {   // "Open in Finder": a round arrow button
                    visible: frow.isFinder
                    anchors.centerIn: parent
                    width: fan.icon * 0.7; height: width; radius: width / 2
                    color: Tokens.dark ? Qt.rgba(0.2, 0.2, 0.22, 0.92) : Qt.rgba(0.95, 0.95, 0.96, 0.95)
                    border.width: 1; border.color: Tokens.separator
                    SFSymbol { anchors.centerIn: parent; name: "arrow.up.forward"; pointSize: 15; color: Tokens.labelPrimary }
                }
                Rectangle {   // the name label, to the left of the icon
                    anchors { right: parent.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    width: Math.min(260, lbl.implicitWidth + 18); height: 24; radius: 7
                    color: fma.containsMouse ? Tokens.accent : Qt.rgba(0.11, 0.11, 0.12, 0.86)
                    Text {
                        id: lbl
                        anchors { fill: parent; leftMargin: 9; rightMargin: 9 }
                        verticalAlignment: Text.AlignVCenter
                        text: frow.isFinder ? (fan.more > 0 ? fan.more + " More in Finder" : "Open in Finder") : (frow.entry.name || "")
                        elide: Text.ElideMiddle
                        font: Tokens.bodyFont
                        color: "white"
                    }
                }
                MouseArea {
                    id: fma
                    anchors { fill: parent; leftMargin: -270 }
                    hoverEnabled: true
                    onClicked: frow.isFinder ? pop.openFolder() : pop.openItem(frow.index)
                }
            }
        }
    }

    // ---------------------------------------------------------------- Grid
    // A glass panel: the folder's name on top, icons with names in a scrolling grid, "Open in Finder" below.
    Capsule {
        id: grid
        readonly property bool isTile: true
        visible: pop.view === "grid"
        radius: Tokens.widgetRadius   // = glass.surfaces shelf-stack (22)
        readonly property real cell: 96
        readonly property int cols: pop.stack ? Math.max(3, Math.min(7, Math.ceil(Math.sqrt(pop.stack.count * 1.6)))) : 3
        readonly property int rows: pop.stack ? Math.ceil(pop.stack.count / cols) : 0
        width: cols * cell + 32
        height: Math.min(pop.anchor.y - Tokens.menuBarHeight - 40, 46 + rows * (cell + 8) + 54)
        x: pop.panelX(width)
        y: pop.anchor.y - pop.gap - height + (1 - pop.t) * 16
        opacity: pop.t
        onXChanged: Qt.callLater(pop.syncBlur)
        onYChanged: Qt.callLater(pop.syncBlur)
        onHeightChanged: Qt.callLater(pop.syncBlur)
        MouseArea { anchors.fill: parent }   // clicks inside don't close
        Text {
            id: gtitle
            anchors { top: parent.top; topMargin: 14; horizontalCenter: parent.horizontalCenter }
            text: pop.stack ? pop.stack.title : ""
            font: Tokens.headlineStyleFont
            color: Tokens.labelPrimary
        }
        GridView {
            id: gv
            anchors { top: gtitle.bottom; topMargin: 10; left: parent.left; leftMargin: 16; right: parent.right; rightMargin: 16
                      bottom: gbtn.top; bottomMargin: 8 }
            clip: true
            cellWidth: grid.cell; cellHeight: grid.cell + 8
            model: grid.visible ? pop.stack : null
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item {
                id: gcell
                required property int index
                required property string name
                required property url url
                required property string iconName
                required property bool isImage
                width: grid.cell; height: grid.cell + 8
                Rectangle { anchors { fill: parent; margins: 2 } radius: 10; color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.06); visible: gma.containsMouse }
                FileIcon { y: 6; anchors.horizontalCenter: parent.horizontalCenter; size: 56; url: gcell.url; iconName: gcell.iconName; fileName: gcell.name; isImage: gcell.isImage }
                Text {
                    anchors { top: parent.top; topMargin: 66; left: parent.left; right: parent.right; leftMargin: 4; rightMargin: 4 }
                    horizontalAlignment: Text.AlignHCenter
                    text: gcell.name
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 2
                    elide: Text.ElideMiddle
                    font: Tokens.caption1StyleFont
                    color: Tokens.labelPrimary
                }
                MouseArea { id: gma; anchors.fill: parent; hoverEnabled: true; onClicked: pop.openItem(gcell.index) }
            }
        }
        Rectangle {
            id: gbtn
            anchors { bottom: parent.bottom; bottomMargin: 14; horizontalCenter: parent.horizontalCenter }
            width: gbl.implicitWidth + 28; height: 26; radius: 13
            color: gbma.containsMouse ? Qt.rgba(1, 1, 1, Tokens.dark ? 0.22 : 0.7) : Qt.rgba(1, 1, 1, Tokens.dark ? 0.14 : 0.5)
            Text { id: gbl; anchors.centerIn: parent; text: "Open in Finder"; font: Tokens.bodyFont; color: Tokens.labelPrimary }
            MouseArea { id: gbma; anchors.fill: parent; hoverEnabled: true; onClicked: pop.openFolder() }
        }
    }

    // ---------------------------------------------------------------- List
    // A menu-like glass panel: small icon + name per row, "Open in Finder" at the bottom.
    Capsule {
        id: list
        readonly property bool isTile: true
        visible: pop.view === "list"
        radius: Tokens.menuRadius
        width: 280
        height: Math.min(pop.anchor.y - Tokens.menuBarHeight - 40, (pop.stack ? pop.stack.count : 0) * 24 + 10 + 34)
        x: pop.panelX(width)
        y: pop.anchor.y - pop.gap - height
        opacity: pop.t
        onXChanged: Qt.callLater(pop.syncBlur)
        onYChanged: Qt.callLater(pop.syncBlur)
        onHeightChanged: Qt.callLater(pop.syncBlur)
        MouseArea { anchors.fill: parent }
        ListView {
            id: lv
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
                FileIcon { x: 8; anchors.verticalCenter: parent.verticalCenter; size: 18; url: lrow.url; iconName: lrow.iconName; fileName: lrow.name; isImage: lrow.isImage }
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
                    color: lma.containsMouse ? "white" : Tokens.labelSecondary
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
