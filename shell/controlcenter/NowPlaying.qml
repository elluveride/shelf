import QtQuick
import ShelfKit
import ShelfShell
import "../desktop"

// Now Playing module (2x2, r28): the most recently active MPRIS player (Media backend, shared with the Now Playing
// widget): artwork, title, artist and working previous / play-pause / next. "Not Playing" without a player.
// The artwork and the title open the player's app; the rest of the tile opens the module up (NowPlayingDetail).
// Transport glyph centres and the artwork box are measured (SPEC-cc-menus-switcher.md 1).
Item {
    id: m
    anchors.fill: parent
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelDim
    readonly property bool has: Media.available
    signal detailRequested()
    function openPlayer() { Media.open(); ShellState.controlCenterOpen = false }
    HoverHandler { id: over }
    MouseArea { anchors.fill: parent; objectName: "npExpand"; onClicked: m.detailRequested() }
    SFSymbol {
        anchors { right: parent.right; rightMargin: Tokens.controlCenterArtX; top: parent.top; topMargin: Tokens.controlCenterArtY }
        name: "chevron.right"; pointSize: Tokens.controlCenterNpExpandGlyph; color: m.ink2
        opacity: over.hovered ? 1 : 0
        Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeInOut" } }
    }
    AlbumArt {
        x: Tokens.controlCenterArtX; y: Tokens.controlCenterArtY
        width: Tokens.controlCenterArtSize; height: width; radius: Tokens.controlCenterArtRadius
        color: Tokens.ccArtwork; ink: m.has ? m.ink2 : "transparent"   // an empty tile while nothing plays (ref)
        clickable: true
        onClicked: m.openPlayer()
    }
    Column {
        id: labels
        x: Tokens.controlCenterNpTitleX; y: Tokens.controlCenterNpTitleY - (artist.visible ? artist.height : 0)
        width: m.width - x - Tokens.controlCenterArtX
        Text {
            width: parent.width; elide: Text.ElideRight
            horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText   // titles come from web pages
            text: m.has ? (Media.title || Media.identity) : qsTr("Not Playing")
            font: Tokens.bodyStyleEmphasizedFont
            color: m.ink
        }
        Text {
            id: artist
            width: parent.width; elide: Text.ElideRight
            horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText
            visible: m.has && text !== ""
            text: Media.artist
            font: Tokens.subheadlineStyleFont
            color: m.ink2
        }
    }
    MouseArea { anchors.fill: labels; onClicked: m.openPlayer() }
    component Transport: SFSymbol {
        id: t
        property real cx
        property bool active: true
        signal activated()
        x: cx - width / 2; y: Tokens.controlCenterNpTransportY - height / 2
        // disabled ones still take the click: it must not reach the tile behind
        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: if (t.active) t.activated() }
    }
    Transport {
        cx: Tokens.controlCenterNpPrevX
        name: "backward.fill"; pointSize: Tokens.controlCenterNpSkipGlyph; color: m.ink2; opacity: active || !m.has ? 1 : Tokens.settingsDisabledOpacity
        active: m.has && Media.canPrevious
        onActivated: Media.previous()
    }
    Transport {
        cx: Tokens.controlCenterNpPlayX
        name: m.has && Media.playing ? "pause.fill" : "play.fill"; pointSize: Tokens.controlCenterNpPlayGlyph; color: m.ink; opacity: active || !m.has ? 0.85 : Tokens.settingsDisabledOpacity
        active: m.has && Media.canPlayPause
        onActivated: Media.playPause()
    }
    Transport {
        cx: Tokens.controlCenterNpNextX
        name: "forward.fill"; pointSize: Tokens.controlCenterNpSkipGlyph; color: m.ink2; opacity: active || !m.has ? 1 : Tokens.settingsDisabledOpacity
        active: m.has && Media.canNext
        onActivated: Media.next()
    }
}
