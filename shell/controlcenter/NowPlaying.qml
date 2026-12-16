import QtQuick
import ShelfKit
import ShelfShell

// Now Playing module (2x2, r28): the most recently active MPRIS player (Media backend, shared with the Now Playing
// widget): artwork, title, artist and working previous / play-pause / next. "Not Playing" without a player.
// Transport glyph centres and the artwork box are measured (SPEC-cc-menus-switcher.md 1).
Item {
    id: m
    anchors.fill: parent
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelDim
    readonly property bool has: Media.available
    Rectangle {
        x: Tokens.controlCenterArtX; y: Tokens.controlCenterArtY
        width: Tokens.controlCenterArtSize; height: width; radius: Tokens.controlCenterArtRadius
        color: Tokens.ccArtwork
        clip: true
        Image {
            anchors.fill: parent
            visible: status === Image.Ready
            source: m.has ? Media.artUrl : ""
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
    }
    Column {
        x: Tokens.controlCenterNpTitleX; y: Tokens.controlCenterNpTitleY
        width: m.width - x - Tokens.controlCenterArtX
        Text {
            width: parent.width; elide: Text.ElideRight
            text: m.has ? (Media.title || Media.identity) : qsTr("Not Playing")
            font: Tokens.bodyStyleEmphasizedFont
            color: m.ink
        }
        Text {
            width: parent.width; elide: Text.ElideRight
            visible: m.has && text !== ""
            text: Media.artist
            font: Tokens.subheadlineStyleFont
            color: m.ink2
        }
    }
    component Transport: SFSymbol {
        id: t
        property real cx
        property bool active: true
        signal activated()
        x: cx - width / 2; y: Tokens.controlCenterNpTransportY - height / 2
        MouseArea { anchors.fill: parent; anchors.margins: -6; enabled: t.active; onClicked: t.activated() }
    }
    Transport {
        cx: Tokens.controlCenterNpPrevX
        name: "backward.fill"; pointSize: Tokens.controlCenterNpSkipGlyph; color: m.ink2
        active: m.has && Media.canPrevious
        onActivated: Media.previous()
    }
    Transport {
        cx: Tokens.controlCenterNpPlayX
        name: m.has && Media.playing ? "pause.fill" : "play.fill"; pointSize: Tokens.controlCenterNpPlayGlyph; color: m.ink; opacity: 0.85
        active: m.has
        onActivated: Media.playPause()
    }
    Transport {
        cx: Tokens.controlCenterNpNextX
        name: "forward.fill"; pointSize: Tokens.controlCenterNpSkipGlyph; color: m.ink2
        active: m.has && Media.canNext
        onActivated: Media.next()
    }
}
