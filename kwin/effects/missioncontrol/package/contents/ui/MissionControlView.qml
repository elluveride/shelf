import QtQuick
import QtCore
import org.kde.kwin
import org.kde.kwin as KWin
import org.kde.kwin.private.effects

// One screen of Mission Control: dimmed wallpaper, Spaces bar on top, the current Space's windows spread below.
FocusScope {
    id: view
    required property QtObject mc
    readonly property QtObject output: SceneView.screen   // attached; must be the unqualified form
    readonly property real t: mc.progress
    property int hovered: -1
    // window being dragged to another Space, and the ghost's position
    property QtObject dragWindow: null
    property point dragPos
    function endDrag() {
        if (!dragWindow) return
        const p = bar.mapFromItem(view, dragPos.x, dragPos.y)
        const d = bar.desktopAt(p.x, p.y)
        if (d && dragWindow.desktops.indexOf(d) < 0) dragWindow.desktops = [d]
        dragWindow = null
    }
    focus: true

    Keys.onEscapePressed: mc.close()
    Keys.onReturnPressed: { const c = cells.itemAt(view.hovered); mc.close(c ? c.window : null) }

    // Shelf's wallpaper is a shelf-shell layer surface, not a Plasma wallpaper (DesktopBackground would be black);
    // the shell publishes the current file at ~/.cache/shelf/lock-wallpaper.
    Rectangle { anchors.fill: parent; color: "#1c1c1e" }
    Image {
        anchors.fill: parent
        source: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
        fillMode: Image.PreserveAspectCrop
        sourceSize: Qt.size(width, height)
        asynchronous: true
        cache: false
    }
    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.30 * view.t }
    MouseArea { anchors.fill: parent; onClicked: mc.close() }   // click on the background = back to the desktop

    SpacesBar {
        id: bar
        mc: view.mc
        dragging: view.dragWindow !== null
        screenW: view.width
        screenH: view.height
        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: 10 }
        opacity: view.t
        y: -height * (1 - view.t)
        visible: mc.mode === "all"
    }

    KWin.WindowThumbnail {   // drag ghost
        visible: view.dragWindow !== null
        z: 10000
        wId: view.dragWindow ? view.dragWindow.internalId : ""
        width: view.dragWindow ? Math.min(240, view.dragWindow.width * 0.25) : 0
        height: view.dragWindow ? width * view.dragWindow.height / Math.max(1, view.dragWindow.width) : 0
        x: view.dragPos.x - width / 2
        y: view.dragPos.y - height / 2
        opacity: 0.9
    }

    ExpoLayout {
        id: expo
        x: 48
        y: bar.expanded ? bar.y + bar.height + 24 : 96
        Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        width: parent.width - 96
        height: parent.height - y - 110      // leave the Dock area clear, as macOS does
        placementMode: width >= height ? ExpoLayout.Rows : ExpoLayout.Columns
        maxScale: 1
        Repeater {
            id: cells
            model: KWin.WindowFilterModel {
                windowModel: KWin.WindowModel {}
                desktop: KWin.Workspace.currentDesktop
                screenName: view.output.name
                windowType: KWin.WindowFilterModel.Normal | KWin.WindowFilterModel.Dialog
                minimizedWindows: false
            }
            delegate: ExpoCell {
                id: cell
                required property QtObject window
                required property int index
                // skipSwitcher: shelf-shell's own layer surfaces (menu bar, Dock, desktop) and other helpers
                readonly property bool candidate: !window.skipSwitcher
                readonly property bool shown: candidate && (mc.mode !== "app" || window.resourceClass === mc.activeClass)
                layout: expo
                shouldLayout: shown
                partialActivationFactor: view.t
                naturalX: window && window.output ? window.x - window.output.geometry.x - expo.x : 0   // null while a delegate is torn down
                naturalY: window && window.output ? window.y - window.output.geometry.y - expo.y : 0
                naturalWidth: window.width
                naturalHeight: window.height
                persistentKey: window.internalId
                bottomMargin: 26                  // room for the title pill

                contentItem: Item {
                    parent: expo
                    visible: cell.candidate && (cell.shown || view.t < 1)
                    opacity: (cell.shown ? 1 : 1 - view.t) * (view.dragWindow === cell.window ? 0.35 : 1)
                    z: cell.window.stackingOrder
                    KWin.WindowThumbnail {
                        id: thumb
                        anchors.fill: parent
                        wId: cell.window.internalId
                    }
                    Rectangle {   // hover ring (accent), macOS draws it just outside the window
                        anchors { fill: parent; margins: -4 }
                        radius: 14
                        color: "transparent"
                        border.width: 3
                        border.color: "#0a84ff"
                        visible: view.hovered === cell.index && view.t > 0.9
                    }
                    Rectangle {   // title pill under the hovered window
                        visible: view.hovered === cell.index && view.t > 0.9
                        anchors { top: parent.bottom; topMargin: 8; horizontalCenter: parent.horizontalCenter }
                        width: Math.min(parent.width + 40, title.implicitWidth + 20)
                        height: 22
                        radius: 11
                        color: Qt.rgba(0.12, 0.12, 0.13, 0.82)
                        Text {
                            id: title
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, parent.width - 20)
                            elide: Text.ElideRight
                            text: cell.window.caption
                            color: "white"
                            font.pixelSize: 12
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: view.t > 0.5 && cell.shown
                        property point pressAt
                        onEntered: view.hovered = cell.index
                        onExited: if (view.hovered === cell.index) view.hovered = -1
                        onPressed: (m) => pressAt = Qt.point(m.x, m.y)
                        onPositionChanged: (m) => {
                            if (!pressed) return
                            if (!view.dragWindow && Math.hypot(m.x - pressAt.x, m.y - pressAt.y) > 8) view.dragWindow = cell.window
                            if (view.dragWindow) view.dragPos = mapToItem(view, m.x, m.y)
                        }
                        onReleased: if (view.dragWindow) view.endDrag()
                        onClicked: if (!view.dragWindow) mc.close(cell.window)
                    }
                }
            }
        }
    }
}
