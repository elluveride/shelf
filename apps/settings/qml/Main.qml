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
        value: ShellSettings.iconStyle === "dark-always" || (ShellSettings.iconStyle === "dark-auto" && ShellSettings.darkNow)
    }
    Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    Binding {
        target: Tokens; property: "glassOpacity"; when: ShellSettings.glassOpacity >= 0
        value: ShellSettings.glassOpacity
    }
    // Settings > Accessibility (the shell binds the same keys)
    Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    Binding { target: Tokens; property: "reduceTransparency"; value: ShellSettings.reduceTransparency || ShellSettings.increaseContrast }
    Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast }

    function openPane(id) {
        id = String(id)
        if (!Panes.find(id) || id === pane)
            return
        const h = history.slice(0, historyIndex + 1)
        h.push(id)
        history = h
        historyIndex = h.length - 1
        pane = id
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
        if (p)
            loader.setSource(Qt.resolvedUrl(p.file), { paneId: pane })
    }
    Component.onCompleted: {
        openPane(Panes.find(initialPane) ? initialPane : "appearance")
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
        color: Tokens.settingsContent

        Sidebar {
            id: sidebar
            window: win
            width: Tokens.settingsSidebarWidth
            height: parent.height
        }
        Item {
            id: content
            x: sidebar.width
            width: parent.width - x
            height: parent.height
            Flickable {
                id: flick
                anchors.fill: parent
                anchors.bottomMargin: Tokens.windowRadius / 2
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
                Connections {
                    target: loader.item
                    ignoreUnknownSignals: true
                    function onNavigate(target) { win.openPane(target) }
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
