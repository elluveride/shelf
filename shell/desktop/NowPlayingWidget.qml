import QtQuick
import ShelfKit
import ShelfShell

// Now Playing widget: the most recently active MPRIS player (Media, org.mpris.MediaPlayer2.* on the session
// bus): album art, title, artist and the player's name, with previous / play-pause / next buttons (macOS widgets are
// interactive). small = art + play/pause on top, title and artist below; medium = big art on the left, text and
// the three buttons on the right. Nothing playing: a music-note placeholder and "Not Playing".
// A click beside the buttons opens the player's app, or Music when nothing plays (Desktop.qml, NotificationCenter.qml).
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
    component Line: Text {   // titles come from web pages: never markup, always from the left
        width: parent.width; elide: Text.ElideRight
        horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText
        visible: text !== ""
    }
    component AppLine: Row {   // which app it is
        id: appLine
        property QtObject look
        property font font
        spacing: Tokens.widgetsWeatherHourGap / 2
        AppIcon {
            visible: Media.appId !== ""
            anchors.verticalCenter: parent.verticalCenter
            name: visible ? AppsModel.forAppId(Media.appId).icon || Media.appId : ""
            size: Tokens.widgetsNowPlayingAppIcon
        }
        Line { width: Math.min(implicitWidth, appLine.parent.width - Tokens.widgetsNowPlayingAppIcon - appLine.spacing)
               text: Media.identity; font: appLine.font; color: appLine.look.inkSecondary }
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
            hoverEnabled: b.enabledHere
            onClicked: if (b.enabledHere) b.activated()   // a dimmed one takes the click too: the card behind opens the app
        }
    }

    // ---- small
    Item {
        visible: np.size === "small"
        anchors.fill: parent
        AlbumArt { id: smallArt; has: np.has; width: np.art; height: np.art; radius: Tokens.widgetsNowPlayingArtRadius
                   color: np.look.dimmed ? Tokens.widgetDimRingTrack : Tokens.widgetNowPlayingArtEmpty; ink: np.look.inkSecondary; dim: np.look.dimmed ? 0.6 : 1 }
        Button {
            look: np.look
            anchors { right: parent.right; top: parent.top }
            disc: true
            glyph: Media.playing && np.has ? "pause.fill" : "play.fill"
            glyphSize: Tokens.widgetsNowPlayingGlyph
            enabledHere: np.has && Media.canPlayPause
            onActivated: Media.playPause()
        }
        Column {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            Line { text: np.titleText; font: Tokens.headlineStyleFont; color: np.look.ink }
            Line { text: np.artistText; font: Tokens.subheadlineStyleFont; color: np.look.inkSecondary }
            AppLine { visible: np.has; look: np.look; font: Tokens.caption2StyleFont }
        }
    }

    // ---- medium
    Item {
        visible: np.size === "medium"
        anchors.fill: parent
        AlbumArt { id: bigArt; has: np.has; width: np.art; height: np.art; anchors.verticalCenter: parent.verticalCenter; radius: Tokens.widgetsNowPlayingArtRadius
                   color: np.look.dimmed ? Tokens.widgetDimRingTrack : Tokens.widgetNowPlayingArtEmpty; ink: np.look.inkSecondary; dim: np.look.dimmed ? 0.6 : 1 }
        Column {
            anchors { left: bigArt.right; leftMargin: Tokens.widgetsPadding; right: parent.right; top: parent.top }
            spacing: Tokens.widgetsWeatherLineGap
            AppLine { visible: np.has; look: np.look; font: Tokens.caption1StyleEmphasizedFont }
            Line { maximumLineCount: 2; wrapMode: Text.Wrap; text: np.titleText; font: Tokens.headlineStyleFont; color: np.look.ink }
            Line { text: np.artistText; font: Tokens.subheadlineStyleFont; color: np.look.inkSecondary }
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
                enabledHere: np.has && Media.canPlayPause
                onActivated: Media.playPause()
            }
            Button { look: np.look; glyph: "forward.fill"; enabledHere: np.has && Media.canNext; onActivated: Media.next() }
        }
    }
}
