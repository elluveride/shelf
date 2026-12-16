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
    property QtObject output: null      // this display (KWin LogicalOutput)
    property QtObject current: null     // this display's current Space
    property bool dragging: false
    property QtObject hoverDesk: null   // Space under a dragged window (MissionControlView sets it)
    property bool hoverPlus: false
    property real screenW: 1440
    property real screenH: 900
    readonly property real cardH: tk.thumbHeight
    readonly property real cardW: Math.round(cardH * screenW / screenH)
    readonly property real gap: tk.thumbGap
    readonly property url wallpaper: mc.wallpaper   // preloaded (main.qml)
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
            // only Light lifts saturation; Dark (0) would be an identity pass, an extra offscreen layer for nothing
            layer.enabled: (bar.tk.dark ? bar.tk.bandSaturationDark : bar.tk.bandSaturationLight) !== 0
            layer.effect: MultiEffect {
                saturation: bar.tk.dark ? bar.tk.bandSaturationDark : bar.tk.bandSaturationLight
            }
        }
        Rectangle { anchors.fill: parent; color: bar.tk.band }
    }

    // add a Space after the last one; returns it
    function addSpace() {
        const n = KWin.Workspace.desktops.length
        KWin.Workspace.createDesktop(n, "Desktop " + (n + 1))
        return KWin.Workspace.desktops[n] || null
    }
    function overPlus(x, y) {
        const p = plusText.mapFromItem(bar, x, y)
        return p.x >= -bar.tk.plusSize && p.y >= -bar.tk.plusSize && p.x <= plusText.width + bar.tk.plusSize
               && p.y <= plusText.height + bar.tk.plusSize
    }
    readonly property real pitch: cardW + gap
    property int reorderFrom: -1      // index of the thumbnail being dragged to a new place
    property real reorderDx: 0
    readonly property int reorderTo: reorderFrom < 0 ? -1
        : Math.max(0, Math.min(rep.count - 1, reorderFrom + Math.round(reorderDx / pitch)))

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
                required property int index
                readonly property QtObject desk: modelData
                readonly property bool current: desk === bar.current
                readonly property bool fullScreenSpace: bar.mc.isFullScreenSpace(desk)
                width: bar.cardW
                height: bar.cardH + bar.tk.labelCenterBelowThumb * 2
                z: bar.reorderFrom === index ? 10 : 0
                // while one thumbnail is dragged, the others make room where it would land (commit on release)
                transform: Translate {
                    x: bar.reorderFrom === card.index ? bar.reorderDx
                     : bar.reorderFrom < 0 ? 0
                     : (card.index > bar.reorderFrom && card.index <= bar.reorderTo) ? -bar.pitch
                     : (card.index < bar.reorderFrom && card.index >= bar.reorderTo) ? bar.pitch : 0
                    Behavior on x { enabled: bar.reorderFrom >= 0 && bar.reorderFrom !== card.index
                                    NumberAnimation { duration: bar.mc.motion.minSettleMs; easing.type: Easing.BezierSpline
                                                      easing.bezierCurve: bar.mc.motion.curveEaseOut } }
                }

                Item {
                    id: mini
                    width: bar.cardW; height: bar.cardH
                    clip: true
                    Image { anchors.fill: parent; source: bar.wallpaper; fillMode: Image.PreserveAspectCrop
                            sourceSize: Qt.size(bar.cardW * 2, bar.cardH * 2); asynchronous: true }
                    Repeater {
                        model: winModel
                        delegate: KWin.WindowThumbnail {
                            required property QtObject window
                            readonly property rect og: window.output ? window.output.geometry : Qt.rect(0, 0, bar.screenW, bar.screenH)
                            visible: !window.skipSwitcher
                            wId: window.internalId
                            x: (window.x - og.x) * bar.cardW / bar.screenW
                            y: (window.y - og.y) * bar.cardH / bar.screenH
                            width: window.width * bar.cardW / bar.screenW
                            height: window.height * bar.cardH / bar.screenH
                            z: window.stackingOrder
                        }
                    }
                    KWin.WindowFilterModel {
                        id: winModel
                        windowModel: KWin.WindowModel {}
                        desktop: card.desk
                        screenName: bar.output ? bar.output.name : ""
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
                    visible: card.current || drop.containsDrag || (bar.dragging && bar.hoverDesk === card.desk)
                }
                Text {   // name: its centre sits labelCenterBelowThumb under the thumbnail
                    anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.top
                              verticalCenterOffset: bar.cardH + bar.tk.labelCenterBelowThumb }
                    width: Math.min(implicitWidth, bar.cardW + bar.gap - 4)
                    elide: Text.ElideRight
                    text: card.desk.name
                    color: bar.tk.label
                    font.pixelSize: bar.tk.labelSize
                }
                DropArea { id: drop; anchors.fill: parent }
                MouseArea {
                    id: cardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    property real pressX: 0
                    property bool moved: false
                    // in bar coordinates: the card itself moves with the pointer (Translate)
                    onPressed: (m) => { pressX = mapToItem(bar, m.x, m.y).x; moved = false }
                    onPositionChanged: (m) => {
                        if (!pressed) return
                        const dx = mapToItem(bar, m.x, m.y).x - pressX
                        if (!moved && Math.abs(dx) > bar.tk.dragThreshold) { moved = true; bar.reorderFrom = card.index }
                        if (moved) bar.reorderDx = dx
                    }
                    onReleased: {
                        if (!moved) return
                        const to = bar.reorderTo
                        bar.reorderFrom = -1
                        bar.reorderDx = 0
                        if (to !== card.index) KWin.Workspace.moveDesktop(card.desk, to)
                    }
                    onClicked: if (!moved) KWin.Workspace.setCurrentDesktopForScreen(card.desk, bar.output)
                }
                Timer {   // macOS shows the remove badge after the pointer rests on a Space for a moment
                    id: badgeDelay
                    property bool triggeredOnce: false
                    interval: bar.tk.closeBadgeHoverMs
                    running: cardMouse.containsMouse && !cardMouse.pressed
                }
                Rectangle {   // remove badge (a full-screen Space: leaves full screen instead)
                    id: badge
                    readonly property bool shown: (badgeDelay.triggeredOnce || closeMouse.containsMouse)
                                                  && (cardMouse.containsMouse || closeMouse.containsMouse)
                                                  && (rep.count > 1 || card.fullScreenSpace) && bar.reorderFrom < 0
                    x: -width / 2; y: -height / 2
                    width: bar.tk.closeBadgeSize; height: width
                    radius: width / 2
                    color: bar.tk.closeBadge
                    visible: shown
                    Repeater {
                        model: 2
                        Rectangle {
                            required property int index
                            anchors.centerIn: parent
                            width: bar.tk.closeBadgeCross * Math.SQRT2; height: bar.tk.closeBadgeStroke
                            radius: height / 2
                            rotation: index ? -45 : 45
                            color: bar.tk.closeBadgeGlyph
                            antialiasing: true
                        }
                    }
                    MouseArea {
                        id: closeMouse
                        anchors { fill: parent; margins: -4 }
                        hoverEnabled: true
                        onClicked: bar.mc.removeSpace(card.desk)
                    }
                }
                Connections {
                    target: badgeDelay
                    function onTriggered() { badgeDelay.triggeredOnce = true }
                }
                Connections {
                    target: cardMouse
                    function onContainsMouseChanged() { if (!cardMouse.containsMouse && !closeMouse.containsMouse) badgeDelay.triggeredOnce = false }
                }
            }
        }
    }
    Text {   // add a Space: centred plusRightInset from the right edge, on the thumbnails' centre line
        id: plusText
        x: bar.width - bar.tk.plusRightInset - width / 2
        anchors { verticalCenter: row.top; verticalCenterOffset: bar.cardH / 2 }
        text: "+"
        color: bar.tk.plus
        opacity: plus.containsMouse || (bar.dragging && bar.hoverPlus) ? 1 : 0.85
        font.pixelSize: bar.tk.plusSize
        font.weight: Font.Light
        MouseArea {
            id: plus
            anchors { fill: parent; margins: -8 }
            hoverEnabled: true
            onClicked: bar.addSpace()
        }
    }
}
