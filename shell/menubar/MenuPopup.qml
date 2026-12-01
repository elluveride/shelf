import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "Menus.js" as Menus

// Open menu: a full-screen overlay below the menu bar (catches outside clicks, keyboard), with glass only behind
// the panel via setBlurRect. Golden Gate menus: text-only items, rounded 10, accent highlight.
Window {
    id: pop
    width: screen ? screen.width : 1440
    height: screen ? screen.height - Tokens.menuBarHeight : 876
    color: "transparent"
    title: "shelf-dropdown"
    visible: false
    readonly property string menu: ShellState.openMenu
    property var items: Menus.items(menu, ShellState.activeApp, "Tanner")
    property int current: -1

    Component.onCompleted: {
        LayerShell.configure(pop, "shelf-dropdown", ["top", "bottom", "left", "right"], 0, "overlay", "exclusive")
        visible = Qt.binding(() => pop.menu !== "")
    }
    onMenuChanged: current = -1
    function syncBlur() { LayerShell.setBlurRect(pop, panel.x, panel.y, panel.width, panel.height) }
    onVisibleChanged: if (visible) { syncBlur(); keys.forceActiveFocus() }

    function activate(i) {
        const it = items[i]
        if (!it || it.separator || it.disabled || it.search) return
        ShellState.openMenu = ""
        if (!it.action) return
        if (it.action.startsWith("launch:")) AppsModel.launch(it.action.slice(7))
        else console.info("menu action not wired yet:", it.action)  // session actions land with startshelf (M3)
    }
    function step(d) {
        for (let n = 0, i = current; n < items.length; ++n) {
            i = (i + d + items.length) % items.length
            if (!items[i].separator && !items[i].disabled) { current = i; return }
        }
    }

    MouseArea { anchors.fill: parent; onPressed: ShellState.openMenu = "" }

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: ShellState.openMenu = ""
        Keys.onUpPressed: pop.step(-1)
        Keys.onDownPressed: pop.step(1)
        Keys.onReturnPressed: pop.activate(pop.current)
        Keys.onEnterPressed: pop.activate(pop.current)
    }

    Item {
        id: panel
        x: Math.min(ShellState.menuX, pop.width - width - 6)
        y: 2
        width: Math.max(220, col.implicitWidth + 10)
        height: col.implicitHeight + 10
        onXChanged: pop.syncBlur()
        onHeightChanged: pop.syncBlur()
        onWidthChanged: pop.syncBlur()

        Rectangle {
            anchors.fill: parent
            radius: Tokens.menuRadius
            color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Math.min(0.94, Tokens.glassTint.a + 0.18))
            border.width: 1
            border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10)
        }
        MouseArea { anchors.fill: parent }  // clicks inside don't close
        Column {
            id: col
            x: 5; y: 5
            width: parent.width - 10
            Repeater {
                model: pop.items
                delegate: Item {
                    id: row
                    required property var modelData
                    required property int index
                    width: col.width
                    implicitWidth: label.implicitWidth + (sc.text ? sc.implicitWidth + 40 : 0) + 30
                    height: modelData.separator ? 11 : 22
                    readonly property bool hot: pop.current === index && !modelData.separator && !modelData.disabled
                    Rectangle {
                        visible: row.modelData.separator === true
                        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 10 }
                        height: 1
                        color: Tokens.separator
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: 5
                        color: Tokens.accent
                        visible: row.hot
                    }
                    Text {
                        id: label
                        visible: !row.modelData.separator
                        anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                        text: row.modelData.text || ""
                        font: Tokens.bodyFont
                        color: row.hot ? "white" : row.modelData.disabled ? Tokens.labelTertiary : Tokens.labelPrimary
                    }
                    Text {
                        id: sc
                        visible: !row.modelData.separator
                        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                        text: row.modelData.submenu ? "\u203A" : (row.modelData.shortcut || "")
                        font: row.modelData.submenu ? Tokens.title3StyleFont : Tokens.bodyFont
                        color: row.hot ? "white" : Tokens.labelSecondary
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: pop.current = row.index
                        onClicked: pop.activate(row.index)
                    }
                }
            }
        }
    }
}
