import QtQuick
import QtQml
import ShelfKit
import ShelfShell

// The menu bar over a full-screen app (macOS), and over everything when it hides on the desktop, too (GlassLink.barHides): pushing the pointer against the top edge slides it down; it goes again
// once the pointer has left it and nothing opened from it is open any more. shelf-glass watches the edge
// (kwin/effects/glass/fullscreenbar.h: never while a game holds the pointer). A second MenuBar on the overlay layer,
// because the usual one lies under full-screen windows; it is made the first time it is needed.
QtObject {
    id: fsb
    required property string screenName
    property var screen
    property url wallpaper
    property var bar: null
    readonly property bool shown: !!bar && bar.down

    property bool inside: false
    // what the bar opens: it stays above its own menus and panels
    readonly property bool busy: ShellState.openMenu !== "" || ShellState.controlCenterOpen
                                 || ShellState.notificationCenterOpen || ShellState.spotlightOpen
    property Component barComponent: Component { MenuBar { overlay: true; down: false } }

    property Connections edge: Connections {
        target: GlassLink
        function onFullScreenEdge(screen, inside) {
            if (screen !== fsb.screenName) return
            fsb.inside = inside
            if (inside) fsb.show()
            else fsb.leave.restart()
        }
        function onFullScreenEdgeGone(screen) { if (screen === fsb.screenName) fsb.hide() }
    }
    onBusyChanged: if (!busy) leave.restart()
    property Connections mode: Connections { target: GlassLink; function onBarHidesChanged() { fsb.leave.restart() } }
    // Ctrl+F2 over a full-screen app: the keyboard goes to the main display's bar, so that is the one that slides in
    property Connections keyboard: Connections {
        target: ShellState
        function onMenuBarFocusRequested() {
            if (fsb.screenName === (LayerShell.popupScreen || MainScreen.name) && !GlassLink.barStays.includes(fsb.screenName)
                && (GlassLink.barHides || GlassLink.fullScreenScreens.includes(fsb.screenName))) fsb.show()
        }
    }
    // a moment's grace: a click on a menu title moves the pointer out of the bar before the menu counts as open
    property Timer leave: Timer { interval: Tokens.tileMenuGraceMs; onTriggered: if (!fsb.inside && !fsb.busy) fsb.hide() }

    function show() {
        if (!bar) bar = barComponent.createObject(null, { screen: fsb.screen, wallpaper: fsb.wallpaper })
        if (bar) bar.down = true
    }
    function hide() {
        inside = false
        if (bar) bar.down = false
    }
    onScreenChanged: { if (bar) bar.destroy(); bar = null }
    onWallpaperChanged: if (bar) bar.wallpaper = wallpaper
    Component.onDestruction: if (bar) bar.destroy()
}
