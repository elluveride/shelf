import QtQuick
import QtQuick.Window as QuickWindow
import QtCore

// Where a window dragged to a screen edge will land (IDEA.md 5.3): a pane of clear glass instead of Plasma's
// translucent frame. KWin loads it through kwinrc [Outline] QmlPath and gives it `outline` as a context property.
QuickWindow.Window {
    id: window
    flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
    color: "transparent"
    x: outline.unifiedGeometry.x
    y: outline.unifiedGeometry.y
    width: outline.unifiedGeometry.width
    height: outline.unifiedGeometry.height
    visible: outline.active

    readonly property MCTokens t: MCTokens { dark: shelf.mode !== "light" }
    Settings {
        id: shelf
        category: "Appearance"
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/shelf/shell.conf"
        property string mode: "dark"
    }

    // read by shelf-glass, which draws the blur behind the pane
    readonly property rect shelfGlass: Qt.rect(pane.x, pane.y, pane.width, pane.height)
    readonly property real shelfGlassRadius: t.tilePreviewRadius

    // from the window's own frame to the tile; no jump when the window that holds the pane moves under it
    property bool animated: false
    function put(g, animate) {
        animated = animate
        pane.x = g.x - outline.unifiedGeometry.x + t.tilePreviewInset
        pane.y = g.y - outline.unifiedGeometry.y + t.tilePreviewInset
        pane.width = Math.max(0, g.width - 2 * t.tilePreviewInset)
        pane.height = Math.max(0, g.height - 2 * t.tilePreviewInset)
    }
    onVisibleChanged: {
        if (!visible) return
        const from = outline.visualParentGeometry
        if (from.width > 0 && from.height > 0) { put(from, false); put(outline.geometry, true) }
        else put(outline.geometry, false)
    }
    Connections {
        target: outline
        function onGeometryChanged() { if (window.visible) window.put(outline.geometry, true) }
        function onUnifiedGeometryChanged() { if (window.visible) window.put(outline.geometry, false) }
    }

    Rectangle {
        id: pane
        radius: window.t.tilePreviewRadius
        color: window.t.tilePreview
        border.width: 1
        border.color: window.t.tilePreviewRim
        component Glide: NumberAnimation {
            duration: window.t.minSettleMs
            easing.type: Easing.BezierSpline
            easing.bezierCurve: window.t.curveEaseOut
        }
        Behavior on x { enabled: window.animated; Glide {} }
        Behavior on y { enabled: window.animated; Glide {} }
        Behavior on width { enabled: window.animated; Glide {} }
        Behavior on height { enabled: window.animated; Glide {} }
    }
}
