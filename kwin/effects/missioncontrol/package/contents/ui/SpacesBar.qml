import QtQuick
import QtCore
import QtQuick.Effects
import org.kde.kwin as KWin

// Spaces bar (5.8), as in Golden Gate (SPEC-dark.md 1; ref 08 @2x for Light): a band across the top over the
// blurred wallpaper (white frost in Light, a black ~20% veil in Dark) holding live thumbnails 90 pt tall (width =
// 90 x screen aspect) 32 pt apart, names 13 pt under them, the band ending 28 pt below the thumbnails. The current
// Space has a #348BFA outline; a thin "+" sits 26 pt from the right edge. Click switches, "+" adds, dropping a
// dragged window on a thumbnail moves it there (desktopAt(), used by MissionControlView). Values: MCTokens (tk).
Item {
    id: bar
    required property QtObject mc
    required property QtObject tk
    property bool dragging: false
    property real screenW: 1440
    property real screenH: 900
    readonly property real cardH: tk.thumbHeight
    readonly property real cardW: Math.round(cardH * screenW / screenH)
    readonly property real gap: tk.thumbGap
    readonly property url wallpaper: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
    width: screenW
    height: tk.thumbTop + tk.thumbHeight + tk.bandBelowThumb

    function desktopAt(x, y) {
        for (let i = 0; i < rep.count; ++i) {
            const c = rep.itemAt(i)
            const p = c.mapFromItem(bar, x, y)
            if (p.x >= 0 && p.y >= 0 && p.x <= c.width && p.y <= c.height) return c.desk
        }
        return null
    }

    // The band: the wallpaper under it, blurred (and a little more saturated in Light), then the veil.
    // The blurred copy is a full-screen image clipped to the band and held still while the bar slides in,
    // so it always lines up with the wallpaper behind it (no dark seam from blurring past the band's edge).
    Item {
        anchors.fill: parent
        clip: true
        Image {
            y: -bar.y
            width: bar.screenW; height: bar.screenH
            source: bar.wallpaper
            fillMode: Image.PreserveAspectCrop
            // A tiny decode, smoothly upscaled, is the blur (MultiEffect's blur showed no effect in KWin's
            // effect scene); MultiEffect only adds Light's saturation lift.
            sourceSize: Qt.size(Math.round(bar.screenW / bar.tk.bandDownscale), Math.round(bar.screenH / bar.tk.bandDownscale))
            smooth: true
            asynchronous: true
            cache: false
            layer.enabled: true
            layer.effect: MultiEffect {
                saturation: bar.tk.dark ? bar.tk.bandSaturationDark : bar.tk.bandSaturationLight
            }
        }
        Rectangle { anchors.fill: parent; color: bar.tk.band }
    }

    Row {
        id: row
        anchors.horizontalCenter: parent.horizontalCenter
        y: bar.tk.thumbTop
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
                height: bar.cardH + bar.tk.labelCenterBelowThumb * 2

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
                    readonly property real w: bar.tk.outlineWidth
                    x: -w; y: -w
                    width: bar.cardW + 2 * w; height: bar.cardH + 2 * w
                    radius: bar.tk.thumbRadius + w
                    color: "transparent"
                    border.width: w
                    border.color: bar.tk.outline
                    visible: card.current || drop.containsDrag
                }
                Text {   // name: its centre sits labelCenterBelowThumb under the thumbnail
                    anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.top
                              verticalCenterOffset: bar.cardH + bar.tk.labelCenterBelowThumb }
                    text: card.desk.name
                    color: bar.tk.label
                    font.pixelSize: bar.tk.labelSize
                }
                DropArea { id: drop; anchors.fill: parent }
                MouseArea { anchors.fill: parent; onClicked: KWin.Workspace.currentDesktop = card.desk }
            }
        }
    }
    Text {   // add a Space: centred plusRightInset from the right edge, on the thumbnails' centre line
        x: bar.width - bar.tk.plusRightInset - width / 2
        anchors { verticalCenter: row.top; verticalCenterOffset: bar.cardH / 2 }
        text: "+"
        color: bar.tk.plus
        opacity: plus.containsMouse ? 1 : 0.85
        font.pixelSize: bar.tk.plusSize
        font.weight: Font.Light
        MouseArea {
            id: plus
            anchors { fill: parent; margins: -8 }
            hoverEnabled: true
            onClicked: KWin.Workspace.createDesktop(KWin.Workspace.desktops.length, "Desktop " + (KWin.Workspace.desktops.length + 1))
        }
    }
}
