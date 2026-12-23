import QtQuick
import QtMultimedia
import ShelfKit

// Video and audio via QtMultimedia: plays at once, like macOS; click or the button toggles play/pause.
// Audio shows the file icon and its details above the controls.
Item {
    id: root
    property var window
    readonly property bool audio: quickLook.kind === "audio"
    readonly property bool broken: player.error !== MediaPlayer.NoError

    MediaPlayer {
        id: player
        source: quickLook.url
        audioOutput: AudioOutput { }
        videoOutput: root.audio ? null : video
        Component.onCompleted: play()
        onMetaDataChanged: {
            const r = metaData.value(MediaMetaData.Resolution)
            if (!root.audio && root.window && r && r.width > 0)
                root.window.natural = Qt.size(r.width, r.height)
        }
    }
    RoundedClip {
        anchors.fill: parent
        visible: !root.audio && !root.broken
        Rectangle { anchors.fill: parent; color: "black" }
        VideoOutput { id: video; anchors.fill: parent }
    }
    GenericPreview {
        anchors.fill: parent
        anchors.bottomMargin: root.broken ? 0 : controls.height
        visible: root.audio || root.broken
    }
    TapHandler { onTapped: player.playing ? player.pause() : player.play() }

    Rectangle {
        id: controls
        visible: !root.broken
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Tokens.quicklookContentInset * 2
        width: Math.min(parent.width - 4 * Tokens.quicklookContentInset, 420)
        height: Tokens.quicklookTitleBarHeight
        radius: height / 2
        color: Tokens.quicklookPanel
        border.width: 1
        border.color: Tokens.quicklookPanelStroke
        SFSymbol {
            id: playGlyph
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            name: player.playing ? "pause.fill" : "play.fill"
            pointSize: 13
            color: Tokens.quicklookGlyph
            TapHandler { onTapped: player.playing ? player.pause() : player.play() }
        }
        Rectangle {
            id: track
            anchors.left: playGlyph.right; anchors.leftMargin: 12
            anchors.right: time.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            height: 4; radius: 2
            color: Tokens.quicklookButton
            Rectangle {
                width: player.duration > 0 ? parent.width * player.position / player.duration : 0
                height: parent.height; radius: 2
                color: Tokens.quicklookGlyph
            }
            TapHandler {
                onTapped: (pt) => { if (player.duration > 0) player.position = player.duration * pt.position.x / track.width }
            }
        }
        Text {
            id: time
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            function fmt(ms) { const s = Math.floor(ms / 1000); return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0") }
            text: fmt(player.position) + " / " + fmt(player.duration)
            font: Tokens.captionFont
            color: Tokens.quicklookSecondaryText
        }
    }
}
