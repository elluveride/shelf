import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell
import "../desktop"
import "../controlcenter"

// Music's MiniPlayer (Window > Switch to MiniPlayer, Opt+Cmd+M): artwork, song, transport and time line in a small piece of
// glass above all windows. Shelf draws it itself, because Zen can't have Shelf's glass; it steers Music's own player (MPRIS),
// also while another one is shown elsewhere. The Music window is closed meanwhile and comes back when this one goes
// (MusicApp.qml). It can be dragged anywhere, to another display too, and remembers its place.
// The surface covers the display and only the panel takes input: a surface that moved with the pointer would jitter.
Window {
    id: mini
    property bool live: true      // OnDemand
    property var home             // the main display
    property var screenFor
    screen: home
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-miniplayer"
    visible: false

    readonly property var music: Media.music
    readonly property bool has: music.available === true
    readonly property color ink: Tokens.labelPrimary
    readonly property color ink2: Tokens.glassSecondary

    PanelMotion {
        id: motion
        window: mini
        target: stage
        open: mini.live && MusicLink.mini && !mini.changing
        origin: Qt.point(panel.x + panel.width / 2, panel.y + panel.height / 2)
        passInput: false
        onShownChanged: if (!shown && mini.changing) mini.arrive()
    }
    Component.onCompleted: {
        place()
        LayerShell.configure(mini, "shelf-miniplayer", ["top", "bottom", "left", "right"], -1, "top", "ondemand")
        visible = Qt.binding(() => motion.shown)
    }
    property int framesToSync: 0   // see VoicePill: the surface may not exist yet when visible flips
    onVisibleChanged: if (visible) { framesToSync = 3; sync(); keys.forceActiveFocus() }
    onFrameSwapped: if (framesToSync > 0) { framesToSync -= 1; sync() }
    onActiveChanged: MusicLink.miniActive = active
    Component.onDestruction: MusicLink.miniActive = false
    function syncBlur() { LayerShell.setBlurRects(mini, [Qt.rect(panel.x, panel.y, panel.width, panel.height)]) }
    function sync() {
        syncBlur()
        if (!motion.open) LayerShell.setInputRect(mini, -1, -1, 1, 1)
        else if (!drag.pressed) LayerShell.setInputRect(mini, panel.x, panel.y, panel.width, panel.height)
    }
    Connections { target: motion; function onOpenChanged() { mini.sync() } }

    // ---- its place
    property bool changing: false   // on the way to another display: a mapped surface can't change it
    property var next: null
    function keep(x, y) {           // whole on the display, below the menu bar
        const e = Tokens.miniPlayerEdge / 2
        panel.x = Math.round(Math.max(e, Math.min(x, width - panel.width - e)))
        panel.y = Math.round(Math.max(Tokens.menuBarHeight + e, Math.min(y, height - panel.height - e)))
    }
    function place() {
        const p = ShellSettings.miniPlayerPlace.split(" ")
        const s = p.length === 3 ? screenFor(p[0]) : null
        if (s) { screen = s; keep(Number(p[1]) || 0, Number(p[2]) || 0) }
        else keep(width, Tokens.menuBarHeight + Tokens.miniPlayerEdge)   // top right, where nothing else lives for long
    }
    function remember() { ShellSettings.miniPlayerPlace = screen.name + " " + panel.x + " " + panel.y }
    function dropped() {
        const x = screen.virtualX + panel.x + panel.width / 2, y = screen.virtualY + panel.y + panel.height / 2
        const over = Qt.application.screens.find((s) => x >= s.virtualX && x < s.virtualX + s.width && y >= s.virtualY && y < s.virtualY + s.height)
        if (over && over.name !== screen.name) {
            next = { screen: over, x: screen.virtualX + panel.x - over.virtualX, y: screen.virtualY + panel.y - over.virtualY }
            changing = true
            return
        }
        keep(panel.x, panel.y)
        remember()
        sync()
    }
    function arrive() {
        screen = next.screen
        keep(next.x, next.y)
        remember()
        changing = false
    }
    onWidthChanged: if (visible) { keep(panel.x, panel.y); sync() }    // the display's size changed
    onHeightChanged: if (visible) { keep(panel.x, panel.y); sync() }

    // ---- Music's keys, while it has the keyboard
    function page(command) { MusicLink.page(command) }
    Item {
        id: keys
        focus: true
        Keys.onPressed: (e) => {
            const cmd = (e.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) !== 0, alt = (e.modifiers & Qt.AltModifier) !== 0
            e.accepted = true
            if (cmd && alt && e.key === Qt.Key_M) MusicLink.miniRequested()
            else if (alt) e.accepted = false
            else if (cmd && e.key === Qt.Key_W) MusicLink.miniRequested()
            else if (e.key === Qt.Key_Space && !cmd) { if (!e.isAutoRepeat) Media.musicCommand("playpause") }
            // Cmd with an arrow; keyd sends it as Home, End, Ctrl+Home, Ctrl+End (keyd/base.conf)
            else if ((cmd && e.key === Qt.Key_Up) || (cmd && e.key === Qt.Key_Home)) mini.page("volume-up")
            else if ((cmd && e.key === Qt.Key_Down) || (cmd && e.key === Qt.Key_End)) mini.page("volume-down")
            else if ((cmd && e.key === Qt.Key_Right) || e.key === Qt.Key_End) Media.musicCommand("next")
            else if ((cmd && e.key === Qt.Key_Left) || e.key === Qt.Key_Home) Media.musicCommand("previous")
            else e.accepted = false
        }
    }

    Item {
        id: stage
        anchors.fill: parent

        Item {
            id: panel
            objectName: "miniPlayer"
            width: Tokens.miniPlayerWidth
            height: col.implicitHeight + 2 * Tokens.miniPlayerPadding
            onHeightChanged: if (mini.visible) { mini.keep(x, y); Qt.callLater(mini.sync) }
            onXChanged: mini.syncBlur()
            onYChanged: mini.syncBlur()
            Accessible.role: Accessible.Pane
            Accessible.name: qsTr("MiniPlayer")
            HoverHandler { id: over }

            Rectangle {   // the menus' glass
                anchors { fill: parent; margins: -Tokens.menuRimWidth * 2 }
                radius: Tokens.miniPlayerRadius + Tokens.menuRimWidth * 2
                color: "transparent"
                border.width: Tokens.menuRimWidth * 2
                border.color: Tokens.menuOutline
            }
            Rectangle { anchors.fill: parent; radius: Tokens.miniPlayerRadius; color: Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.menuVeil }
            GlassRim {
                anchors.fill: parent
                radius: Tokens.miniPlayerRadius
                lightX: 0; lightY: -1
                rimWidth: Tokens.menuRimWidth * 2
                glowWidth: 1; base: 0.35; strength: 0.65; glow: 0
                color: Tokens.menuRim
            }
            MouseArea {
                id: drag
                anchors.fill: parent
                property point from
                property point at
                onPressed: (e) => { from = mapToItem(null, e.x, e.y); at = Qt.point(panel.x, panel.y) }
                onPositionChanged: (e) => {
                    const p = mapToItem(null, e.x, e.y)
                    panel.x = Math.round(at.x + p.x - from.x); panel.y = Math.round(at.y + p.y - from.y)
                }
                onReleased: mini.dropped()
                onCanceled: mini.dropped()
            }

            Column {
                id: col
                x: Tokens.miniPlayerPadding; y: Tokens.miniPlayerPadding
                width: parent.width - 2 * x
                spacing: Tokens.miniPlayerProgressTop
                Item {
                    width: parent.width; height: Tokens.miniPlayerArt
                    AlbumArt {
                        id: art
                        width: Tokens.miniPlayerArt; height: width; radius: Tokens.miniPlayerArtRadius
                        has: mini.has; picture: mini.music.artUrl || ""; app: "Music"
                        color: Tokens.widgetNowPlayingButton; ink: mini.ink2
                        clickable: true
                        onClicked: MusicLink.miniRequested()
                    }
                    Column {
                        anchors { left: art.right; leftMargin: Tokens.miniPlayerGap; right: parent.right; rightMargin: Tokens.miniPlayerButton }
                        Text {
                            width: parent.width; elide: Text.ElideRight
                            horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText   // titles come from web pages
                            text: mini.has && mini.music.title ? mini.music.title : qsTr("Not Playing")
                            font: Tokens.bodyStyleEmphasizedFont; color: mini.ink
                        }
                        Text {
                            width: parent.width; elide: Text.ElideRight; visible: text !== ""
                            horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText
                            text: mini.music.artist || ""
                            font: Tokens.subheadlineStyleFont; color: mini.ink2
                        }
                    }
                    Row {
                        anchors { left: art.right; leftMargin: Tokens.miniPlayerGap; right: parent.right; bottom: parent.bottom }
                        leftPadding: Math.max(0, (width - 3 * Tokens.miniPlayerTransportPitch) / 2)
                        Repeater {
                            model: ["previous", "playpause", "next"]
                            Item {
                                id: b
                                required property string modelData
                                readonly property bool play: modelData === "playpause"
                                readonly property bool usable: mini.has && (play ? mini.music.canPlayPause : modelData === "next" ? mini.music.canNext : mini.music.canPrevious) === true
                                objectName: "mini-" + modelData
                                width: Tokens.miniPlayerTransportPitch; height: Tokens.miniPlayerTransportHeight
                                opacity: usable ? 1 : Tokens.settingsDisabledOpacity
                                Accessible.role: Accessible.Button
                                Accessible.name: play ? (mini.music.playing ? qsTr("Pause") : qsTr("Play")) : modelData === "next" ? qsTr("Next") : qsTr("Previous")
                                Accessible.onPressAction: act()
                                function act() { if (usable) Media.musicCommand(modelData) }
                                SFSymbol {
                                    anchors.centerIn: parent
                                    name: b.play ? (mini.music.playing ? "pause.fill" : "play.fill") : b.modelData === "next" ? "forward.fill" : "backward.fill"
                                    pointSize: b.play ? Tokens.miniPlayerPlayGlyph : Tokens.miniPlayerSkipGlyph
                                    color: mini.ink
                                }
                                MouseArea { anchors.fill: parent; onClicked: b.act() }
                            }
                        }
                    }
                }
                PlayerProgress { width: parent.width; music: true; ink: mini.ink; ink2: mini.ink2; empty: Tokens.widgetRingTrack; fill: mini.ink }
            }
            Item {   // back to the window; there while the pointer is on the panel, as on a Mac
                id: back
                objectName: "mini-back"
                anchors { right: parent.right; top: parent.top; margins: Tokens.miniPlayerPadding / 2 }
                width: Tokens.miniPlayerButton; height: width
                opacity: over.hovered ? 1 : 0
                Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeInOut" } }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Switch from MiniPlayer")
                Accessible.onPressAction: MusicLink.miniRequested()
                Rectangle { anchors.fill: parent; radius: width / 2; color: Tokens.widgetNowPlayingButton }
                SFSymbol { anchors.centerIn: parent; name: "arrow.up.left.and.arrow.down.right"; pointSize: Tokens.miniPlayerButtonGlyph; color: mini.ink }
                MouseArea { anchors.fill: parent; onClicked: MusicLink.miniRequested() }
            }
        }
    }
}
