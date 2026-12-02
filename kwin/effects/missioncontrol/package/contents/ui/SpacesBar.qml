import QtQuick
import QtCore
import org.kde.kwin as KWin

// Spaces bar (5.8). Collapsed: Space names as pills. Hovered, or while a window is dragged: live thumbnails (the
// wallpaper plus every window of that Space, scaled). Click switches Space; "+" adds one; dropping a dragged
// window on a Space moves it there (desktopAt() is used by MissionControlView).
Item {
    id: bar
    required property QtObject mc
    property bool dragging: false
    readonly property bool expanded: hover.hovered || dragging || mc.showSpaces
    property real screenW: 1440
    property real screenH: 900
    readonly property real cardW: 176
    readonly property real cardH: cardW * screenH / screenW
    readonly property url wallpaper: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
    width: row.width
    height: expanded ? cardH + 28 : 30
    Behavior on height { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

    // the Space under a point in this item's coordinates, or null
    function desktopAt(x, y) {
        for (let i = 0; i < rep.count; ++i) {
            const c = rep.itemAt(i)
            const p = c.mapFromItem(bar, x, y)
            if (p.x >= 0 && p.y >= 0 && p.x <= c.width && p.y <= c.height) return c.desk
        }
        return null
    }

    HoverHandler { id: hover }

    Row {
        id: row
        spacing: bar.expanded ? 14 : 8
        Repeater {
            id: rep
            model: KWin.Workspace.desktops
            delegate: Item {
                id: card
                required property QtObject modelData
                readonly property QtObject desk: modelData
                readonly property bool current: desk === KWin.Workspace.currentDesktop
                width: bar.expanded ? bar.cardW : label.implicitWidth + 28
                height: bar.expanded ? bar.cardH + 22 : 30

                Rectangle {   // collapsed pill
                    visible: !bar.expanded
                    anchors.fill: parent
                    radius: 15
                    color: card.current ? Qt.rgba(1, 1, 1, 0.28) : (ma.containsMouse ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.08))
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, card.current ? 0.45 : 0.18)
                }
                Item {        // expanded live thumbnail
                    id: mini
                    visible: bar.expanded
                    width: bar.cardW; height: bar.cardH
                    clip: true
                    Image { anchors.fill: parent; source: bar.wallpaper; fillMode: Image.PreserveAspectCrop
                            sourceSize: Qt.size(bar.cardW * 2, bar.cardH * 2); asynchronous: true; cache: false }
                    Repeater {
                        model: bar.expanded ? winModel : null
                        delegate: KWin.WindowThumbnail {
                            required property QtObject window
                            visible: !window.skipSwitcher
                            wId: window.internalId
                            x: window.x * bar.cardW / bar.screenW
                            y: window.y * bar.cardH / bar.screenH
                            width: window.width * bar.cardW / bar.screenW
                            height: window.height * bar.cardH / bar.screenH
                            z: window.stackingOrder
                        }
                    }
                    KWin.WindowFilterModel {
                        id: winModel
                        windowModel: KWin.WindowModel {}
                        desktop: card.desk
                        windowType: KWin.WindowFilterModel.Normal | KWin.WindowFilterModel.Dialog
                        minimizedWindows: false
                    }
                    Rectangle {   // frame: accent when it's the current Space or a drop target
                        anchors.fill: parent
                        color: "transparent"
                        radius: 6
                        border.width: card.current || drop.containsDrag ? 2 : 1
                        border.color: drop.containsDrag ? "#0a84ff" : Qt.rgba(1, 1, 1, card.current ? 0.8 : 0.3)
                    }
                }
                Text {
                    id: label
                    anchors { horizontalCenter: parent.horizontalCenter
                              verticalCenter: bar.expanded ? undefined : parent.verticalCenter
                              bottom: bar.expanded ? parent.bottom : undefined }
                    text: card.desk.name
                    color: "white"
                    font.pixelSize: bar.expanded ? 11 : 13
                    font.weight: card.current ? Font.DemiBold : Font.Normal
                }
                DropArea { id: drop; anchors.fill: parent }   // highlight only; the drop itself is resolved by desktopAt()
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: KWin.Workspace.currentDesktop = card.desk
                }
            }
        }
        Rectangle {   // add a Space
            anchors.verticalCenter: bar.expanded ? undefined : parent.verticalCenter
            height: 30; width: 30; radius: 15
            y: bar.expanded ? (bar.cardH - height) / 2 : 0
            color: plus.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.10)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.22)
            Text { anchors.centerIn: parent; text: "+"; color: "white"; font.pixelSize: 18 }
            MouseArea {
                id: plus
                anchors.fill: parent
                hoverEnabled: true
                onClicked: KWin.Workspace.createDesktop(KWin.Workspace.desktops.length, "Desktop " + (KWin.Workspace.desktops.length + 1))
            }
        }
    }
}
