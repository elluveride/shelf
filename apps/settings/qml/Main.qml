import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// System Settings window (macOS 27 Golden Gate): frameless, edge-to-edge sidebar, content with grouped boxes.
// The app follows the shell's appearance settings live (same shell.conf, watched by ShellSettings).
Window {
    id: win
    width: Tokens.settingsWindowWidth
    height: Tokens.settingsWindowHeight
    minimumWidth: Tokens.settingsWindowWidth
    maximumWidth: Tokens.settingsWindowWidth
    minimumHeight: Tokens.settingsListTop + 6 * Tokens.settingsRowHeight
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: current ? current.title : qsTr("System Settings")

    readonly property real sidebarWidth: Tokens.settingsSidebarWidth
    readonly property bool sidebarGlass: active && !Tokens.reduceTransparency   // main.cpp keeps the blur behind it
    // the green light: as tall as the screen allows, then back
    property real heightBefore: 0
    function zoom() {
        const dock = ShellSettings.dockPosition === "bottom" && !ShellSettings.dockAutohide
                   ? ShellSettings.dockSize + 2 * Tokens.dockPadding + Tokens.dockBottomMargin : 0
        const tall = Math.floor(Screen.height - Tokens.menuBarHeight - dock)
        if (heightBefore > 0 && height >= tall - 1) { height = heightBefore; heightBefore = 0 }
        else if (height < tall) { heightBefore = height; height = tall }
    }

    property string pane: ""
    property var history: []
    property int historyIndex: -1
    property string query: ""
    readonly property var current: Panes.find(pane)
    readonly property bool canGoBack: historyIndex > 0 || !!(current && current.parent)
    readonly property bool canGoForward: historyIndex < history.length - 1
    // a pane may publish a status line under the toolbar title (Battery: "Fully Charged")
    readonly property string subtitle: loader.item && loader.item.subtitle !== undefined ? loader.item.subtitle : ""

    Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconMode === "dark" || (ShellSettings.iconMode === "auto" && ShellSettings.darkNow)
    }
    Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }
    Binding {
        target: Tokens; property: "glassOpacity"; when: ShellSettings.glassOpacity >= 0
        value: ShellSettings.glassOpacity
    }
    // Settings > Accessibility (the shell binds the same keys)
    Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    Binding { target: Tokens; property: "reduceTransparency"; value: ShellSettings.solidSurfaces }
    Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }

    // "sound", "general/about", "sound#Alert volume" (the row is scrolled to and lit up for a moment), and the same as an
    // x-shelf-settings:// link
    function openPane(id) {
        const to = Panes.split(id)
        id = to.pane
        if (!Panes.find(id))
            return
        wantedRow = to.label
        if (wantedRow !== "")
            rowTimer.restart()
        if (id === pane)
            return
        const h = history.slice(0, historyIndex + 1)
        h.push(id)
        history = h
        historyIndex = h.length - 1
        pane = id
    }
    property string wantedRow: ""
    Timer {   // once the pane's rows have their places (and lists their first answer)
        id: rowTimer
        interval: Tokens.settingsRowJumpDelayMs
        onTriggered: win.showRow(win.wantedRow)
    }
    function rowItem(item, label) {
        const same = (t) => typeof t === "string" && t.replace(/[:.\u2026 ]+$/, "") === label.replace(/[:.\u2026 ]+$/, "")
        for (let i = 0; i < item.children.length; ++i) {
            const c = item.children[i]
            if (!c.visible) continue
            if (same(c.label) || same(c.title)) return c
            if (same(c.text)) return c
            const inner = rowItem(c, label)
            if (inner) return inner
        }
        return null
    }
    function showRow(label) {
        const row = loader.item ? rowItem(loader.item, label) : null
        lit.visible = false
        if (!row) return   // not on this computer right now (no such device): the pane is all there is
        const p = row.mapToItem(flick.contentItem, 0, 0)
        const max = Math.max(0, flick.contentHeight - flick.height)
        flick.contentY = Math.max(0, Math.min(max, p.y + row.height / 2 - flick.height / 2))
        lit.x = p.x; lit.y = p.y; lit.width = row.width; lit.height = row.height
        lit.show()
    }
    function back() {
        if (historyIndex > 0) {
            historyIndex -= 1
            pane = history[historyIndex]
        } else if (current && current.parent) {
            openPane(current.parent)
        }
    }
    function forward() {
        if (canGoForward) {
            historyIndex += 1
            pane = history[historyIndex]
        }
    }
    onPaneChanged: {
        // read the table directly: the `current` binding may not have re-evaluated yet inside this handler
        const p = Panes.find(pane)
        flick.contentY = 0
        lit.visible = false
        if (p)
            loader.setSource(Qt.resolvedUrl(p.file), { paneId: pane })
    }
    Component.onCompleted: {
        openPane(Panes.find(Panes.split(initialPane).pane) ? initialPane : "appearance")
        if (tour) tourTimer.start()
    }
    // --tour (CTest settings-qml-smoke): open every pane and sub-pane once, then quit; main.cpp fails the run on any
    // QML warning
    property int tourIndex: 0
    Timer {
        id: tourTimer
        interval: 150; repeat: true
        onTriggered: {
            const ids = Panes.allIds()
            if (win.tourIndex >= ids.length) { stop(); Qt.quit(); return }
            win.openPane(ids[win.tourIndex++])
        }
    }

    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    Shortcut { sequences: ["Meta+[", "Alt+Left"]; onActivated: win.back() }
    Shortcut { sequences: ["Meta+]", "Alt+Right"]; onActivated: win.forward() }
    Shortcut { sequences: [StandardKey.Find, "Meta+F"]; onActivated: sidebar.focusSearch() }

    Rectangle {
        id: body
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: "transparent"
        Rectangle {
            x: sidebar.width; width: parent.width - x; height: parent.height
            topRightRadius: Tokens.windowRadius; bottomRightRadius: Tokens.windowRadius
            color: Tokens.settingsContent
        }

        Sidebar {
            id: sidebar
            window: win
            glass: win.sidebarGlass
            width: Tokens.settingsSidebarWidth
            height: parent.height
        }
        Item {
            id: content
            x: sidebar.width
            width: parent.width - x
            height: parent.height
            SwipePages {   // two fingers sideways
                anchors { fill: parent; bottomMargin: Tokens.windowRadius / 2 }
                canGoBack: win.canGoBack
                canGoForward: win.canGoForward
                onBack: win.back()
                onForward: win.forward()
                Flickable {
                    id: flick
                    Scroller { of: flick }
                    anchors.fill: parent
                    contentWidth: width
                    contentHeight: Tokens.settingsContentTop + loader.height + Tokens.settingsContentMargin
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    Loader {
                        id: loader
                        x: Tokens.settingsContentMargin
                        y: Tokens.settingsContentTop
                        width: flick.width - 2 * Tokens.settingsContentMargin
                        asynchronous: false
                    }
                    Rectangle {   // the row a search result or link points at
                        id: lit
                        objectName: "litRow"
                        visible: false
                        radius: Tokens.settingsGroupRadius
                        color: "transparent"
                        border.width: 2; border.color: Tokens.accent
                        function show() { visible = true; opacity = 1; hold.restart() }
                        Timer { id: hold; interval: Tokens.settingsRowLitMs; onTriggered: { fade.restart() } }
                        MotionAnimation { id: fade; target: lit; property: "opacity"; to: 0; role: "fade"; curve: "easeInOut"; onFinished: lit.visible = false }
                    }
                    Connections {
                        target: loader.item
                        ignoreUnknownSignals: true
                        function onNavigate(target) { win.openPane(target) }
                    }
                }
            }
            Toolbar {
                window: win
                width: parent.width
            }
        }
        // hairline outline, like every Golden Gate window
        Rectangle {
            anchors.fill: parent
            radius: Tokens.windowRadius
            color: "transparent"
            border.width: 1
            border.color: Tokens.settingsOutline
        }
        MouseArea {   // height is resizable (width is fixed, as on macOS)
            anchors.bottom: parent.bottom
            width: parent.width; height: 5
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge)
        }
    }
}
