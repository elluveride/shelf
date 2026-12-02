import QtQuick
import QtCore
import org.kde.kwin as KWin

// Spaces bar (5.8), as in Golden Gate (ref 08 @2x, 1408x881 pt): a frosted band across the top, 19% of the screen
// tall, holding live thumbnails (10.4% of screen width, 176 pt pitch at 1408) with names under them; the current
// Space has an accent outline; a thin "+" sits 27 pt from the right edge. Click switches, "+" adds, dropping a
// dragged window on a thumbnail moves it there (desktopAt(), used by MissionControlView).
Item {
    id: bar
    required property QtObject mc
    property bool dragging: false
    property real screenW: 1440
    property real screenH: 900
    readonly property real cardW: Math.round(screenW * 0.104)
    readonly property real cardH: Math.round(cardW * screenH / screenW)
    readonly property real gap: Math.round(screenW * 0.0213)      // 30 pt at 1408
    readonly property url wallpaper: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
    width: screenW
    height: Math.round(screenH * 0.192)

    function desktopAt(x, y) {
        for (let i = 0; i < rep.count; ++i) {
            const c = rep.itemAt(i)
            const p = c.mapFromItem(bar, x, y)
            if (p.x >= 0 && p.y >= 0 && p.x <= c.width && p.y <= c.height) return c.desk
        }
        return null
    }

    Rectangle {   // the frosted band: lighter than the wallpaper below it (ref 08 band luminance ~158 vs ~102)
        anchors.fill: parent
        color: Qt.rgba(1, 1, 1, 0.30)
    }

    Row {
        id: row
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(bar.screenH * 0.057)                     // thumbnail top, 50 pt at 881
        spacing: bar.gap
        Repeater {
            id: rep
            model: KWin.Workspace.desktops
            delegate: Item {
                id: card
                required property QtObject modelData
                readonly property QtObject desk: modelData
                readonly property bool current: desk === KWin.Workspace.currentDesktop
                width: bar.cardW
                height: bar.cardH + 26

                Item {
                    id: mini
                    width: bar.cardW; height: bar.cardH
                    clip: true
                    Image { anchors.fill: parent; source: bar.wallpaper; fillMode: Image.PreserveAspectCrop
                            sourceSize: Qt.size(bar.cardW * 2, bar.cardH * 2); asynchronous: true; cache: false }
                    Repeater {
                        model: winModel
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
                }
                Rectangle {   // accent outline on the current Space / drop target, just outside the thumbnail
                    x: -3; y: -3
                    width: bar.cardW + 6; height: bar.cardH + 6
                    radius: 5
                    color: "transparent"
                    border.width: 3
                    border.color: "#0a84ff"
                    visible: card.current || drop.containsDrag
                }
                Text {
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
                    text: card.desk.name
                    color: Qt.rgba(0, 0, 0, 0.85)
                    font.pixelSize: 13
                }
                DropArea { id: drop; anchors.fill: parent }
                MouseArea { anchors.fill: parent; onClicked: KWin.Workspace.currentDesktop = card.desk }
            }
        }
    }
    Text {   // add a Space
        anchors { right: parent.right; rightMargin: Math.round(bar.screenW * 0.014); verticalCenter: row.verticalCenter
                  verticalCenterOffset: -13 }
        text: "+"
        color: Qt.rgba(0, 0, 0, plus.containsMouse ? 0.85 : 0.6)
        font.pixelSize: 34
        font.weight: Font.Light
        MouseArea {
            id: plus
            anchors { fill: parent; margins: -8 }
            hoverEnabled: true
            onClicked: KWin.Workspace.createDesktop(KWin.Workspace.desktops.length, "Desktop " + (KWin.Workspace.desktops.length + 1))
        }
    }
}
