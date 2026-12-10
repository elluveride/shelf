import QtQuick

// Empty title-bar / toolbar space of a frameless window: drag moves the window, double-click zooms (macOS), or
// minimizes / does nothing as set in Settings > Desktop & Dock.
// The move starts only once the pointer has travelled past the drag threshold. Starting it on press handed the
// pointer to the compositor immediately, so a click on any TapHandler control above this area (traffic lights,
// toolbar buttons: TapHandler only takes a passive grab and lets the press through) never got its release.
MouseArea {
    id: area
    property Window window
    property bool zoomOnDoubleClick: true
    signal zoomRequested()
    property point pressAt
    property bool moving: false
    acceptedButtons: Qt.LeftButton
    onPressed: (m) => { pressAt = Qt.point(m.x, m.y); moving = false }
    onPositionChanged: (m) => {
        if (moving || !pressed || !window) return
        if (Math.hypot(m.x - pressAt.x, m.y - pressAt.y) >= Qt.styleHints.startDragDistance) {
            moving = true
            window.startSystemMove()
        }
    }
    onReleased: moving = false
    onCanceled: moving = false
    onDoubleClicked: {
        if (!zoomOnDoubleClick || !window) return
        // Settings > Desktop & Dock > title bar double-click action (KWin's TitlebarDoubleClickCommand)
        const action = AssetPaths.titlebarDoubleClick()
        if (action === "none") return
        if (action === "minimize") { window.showMinimized(); return }
        zoomRequested()
        window.visibility === Window.Maximized ? window.showNormal() : window.showMaximized()
    }
}
