import QtQuick
import ShelfKit
import ShelfShell

// Now Playing widget: the most recently active MPRIS player (Media, org.mpris.MediaPlayer2.* on the session
// bus): album art, title, artist and the player's name, with previous / play-pause / next buttons (macOS widgets are
// interactive). small = art + play/pause on top, title and artist below; medium = big art on the left, text and
// the three buttons on the right. Nothing playing: a music-note placeholder and "Not Playing".
// Buttons are MouseAreas so a press never reaches the desktop's drag / click handlers behind the card.
Item {
    id: np
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property bool preview: false
    readonly property bool has: Media.available && !preview
    readonly property string titleText: has ? (Media.title || Media.identity) : qsTr("Not Playing")
    readonly property string artistText: has ? Media.artist : ""
    readonly property real art: size === "medium" ? Tokens.widgetsNowPlayingArtMedium : Tokens.widgetsNowPlayingArtSmall

    // (inline components don't see this file's ids: they get what they need as properties)
    component Art: Rectangle {
        id: artTile
        property QtObject look
        property url source
        radius: Tokens.widgetsNowPlayingArtRadius
        color: look.dimmed ? Tokens.widgetDimRingTrack : Tokens.widgetNowPlayingArtEmpty
        clip: true
        SFSymbol {
            anchors.centerIn: parent
            visible: cover.status !== Image.Ready
            name: "music.note"
            pointSize: Math.round(parent.width * 0.38)
            color: artTile.look.inkSecondary
        }
        Image {
            id: cover
            anchors.fill: parent
            visible: status === Image.Ready
            source: artTile.source
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: artTile.look.dimmed ? 0.6 : 1
        }
    }
    component Button: Item {
        id: b
        property QtObject look
        property string glyph
        property real glyphSize: Tokens.widgetsNowPlayingGlyph
        property bool disc: false
        property bool enabledHere: true
        signal activated()
        width: Tokens.widgetsNowPlayingButton; height: width
        opacity: enabledHere ? 1 : 0.35
        Rectangle {
            anchors.fill: parent; radius: width / 2
            visible: b.disc || ma.containsMouse
            color: b.look.dimmed ? Tokens.widgetDimRingTrack : Tokens.widgetNowPlayingButton
        }
        SFSymbol { anchors.centerIn: parent; name: b.glyph; pointSize: b.glyphSize; color: b.look.ink }
        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            enabled: b.enabledHere
            onClicked: b.activated()
        }
    }

    // ---- small
    Item {
        visible: np.size === "small"
        anchors.fill: parent
        Art { id: smallArt; look: np.look; source: np.has ? Media.artUrl : ""; width: np.art; height: np.art }
        Button {
            look: np.look
            anchors { right: parent.right; top: parent.top }
            disc: true
            glyph: Media.playing && np.has ? "pause.fill" : "play.fill"
            glyphSize: Tokens.widgetsNowPlayingGlyph
            enabledHere: np.has
            onActivated: Media.playPause()
        }
        Column {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            Text { width: parent.width; elide: Text.ElideRight; text: np.titleText; font: Tokens.headlineStyleFont; color: np.look.ink }
            Text { width: parent.width; elide: Text.ElideRight; visible: text !== ""; text: np.artistText
                   font: Tokens.subheadlineStyleFont; color: np.look.inkSecondary }
            Text { width: parent.width; elide: Text.ElideRight; visible: np.has && text !== ""; text: Media.identity
                   font: Tokens.caption2StyleFont; color: np.look.inkSecondary }
        }
    }

    // ---- medium
    Item {
        visible: np.size === "medium"
        anchors.fill: parent
        Art { id: bigArt; look: np.look; source: np.has ? Media.artUrl : ""; width: np.art; height: np.art; anchors.verticalCenter: parent.verticalCenter }
        Column {
            anchors { left: bigArt.right; leftMargin: Tokens.widgetsPadding; right: parent.right; top: parent.top }
            spacing: Tokens.widgetsWeatherLineGap
            Text { width: parent.width; elide: Text.ElideRight; visible: text !== ""; text: np.has ? Media.identity : ""
                   font: Tokens.caption1StyleEmphasizedFont; color: np.look.inkSecondary }
            Text { width: parent.width; elide: Text.ElideRight; maximumLineCount: 2; wrapMode: Text.Wrap; text: np.titleText
                   font: Tokens.headlineStyleFont; color: np.look.ink }
            Text { width: parent.width; elide: Text.ElideRight; visible: text !== ""; text: np.artistText
                   font: Tokens.subheadlineStyleFont; color: np.look.inkSecondary }
        }
        Row {
            anchors { left: bigArt.right; leftMargin: Tokens.widgetsPadding - (Tokens.widgetsNowPlayingButton - Tokens.widgetsNowPlayingGlyph) / 2
                      bottom: parent.bottom }
            spacing: Tokens.widgetsWeatherHourGap
            Button { look: np.look; glyph: "backward.fill"; enabledHere: np.has && Media.canPrevious; onActivated: Media.previous() }
            Button {
                look: np.look
                glyph: Media.playing && np.has ? "pause.fill" : "play.fill"
                glyphSize: Tokens.widgetsNowPlayingPlayGlyph
                disc: true
                enabledHere: np.has
                onActivated: Media.playPause()
            }
            Button { look: np.look; glyph: "forward.fill"; enabledHere: np.has && Media.canNext; onActivated: Media.next() }
        }
    }
}
