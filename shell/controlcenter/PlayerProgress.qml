import QtQuick
import ShelfKit
import ShelfShell

// Progress of the shown player: a bar to seek with, elapsed time on the left and what remains on the right. Only what
// the player tells: no length (a live stream), nothing shown. The position is asked for only while this is visible.
Item {
    id: m
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelSecondary
    property color empty: Tokens.ccTrackEmpty
    property color fill: Tokens.ccSliderFill
    property bool music: false           // Music's, whatever player is shown elsewhere (the MiniPlayer)
    readonly property real length: music ? Media.music.length || 0 : Media.length
    readonly property bool canSeek: music ? Media.music.canSeek === true : Media.canSeek
    readonly property bool known: length > 0
    property real dragged: -1            // seconds, while the bar is held
    readonly property real at: dragged >= 0 ? dragged : Math.min(music ? Media.musicPosition : Media.position, length)
    height: known ? Tokens.controlCenterNpBarHit + Tokens.controlCenterNpTimeHeight : 0
    visible: known
    onVisibleChanged: Media.watchPosition(m, visible)
    Component.onCompleted: Media.watchPosition(m, visible)
    Accessible.role: Accessible.Slider
    Accessible.name: qsTr("Playback position")

    function clock(s) {
        const t = Math.max(0, Math.floor(s)), h = Math.floor(t / 3600), min = Math.floor(t / 60) % 60, sec = t % 60
        const two = (n) => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(min) + ":" + two(sec) : min + ":" + two(sec)
    }
    component Time: Text {
        y: Tokens.controlCenterNpBarHit
        textFormat: Text.PlainText
        color: m.ink2
        font.family: Tokens.caption1StyleFont.family; font.pixelSize: Tokens.caption1StyleFont.pixelSize
        font.features: ({ "tnum": 1 })
    }

    Rectangle {
        id: track
        y: (Tokens.controlCenterNpBarHit - height) / 2
        width: parent.width; height: Tokens.controlCenterNpBarHeight; radius: height / 2
        color: m.empty
        Rectangle {
            width: m.known ? parent.width * Math.max(0, Math.min(1, m.at / m.length)) : 0
            height: parent.height; radius: height / 2
            color: m.fill
        }
    }
    MouseArea {
        width: parent.width; height: Tokens.controlCenterNpBarHit
        enabled: m.canSeek
        function to(x) { return Math.max(0, Math.min(1, x / width)) * m.length }
        onPressed: (e) => m.dragged = to(e.x)
        onPositionChanged: (e) => { if (pressed) m.dragged = to(e.x) }
        onReleased: { if (m.dragged >= 0) { if (m.music) Media.musicSeek(m.dragged); else Media.seek(m.dragged) } m.dragged = -1 }   // once, not for every pixel
        onCanceled: m.dragged = -1
    }
    Time { text: m.clock(m.at) }
    Time { anchors.right: parent.right; text: "-" + m.clock(Math.floor(m.length) - Math.floor(m.at)) }
}
