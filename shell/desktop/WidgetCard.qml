import QtQuick
import ShelfKit
import ShelfShell
import "Widgets.js" as W

// One widget: the card sized from its grid size, the kind's content, and the edit-mode Remove badge.
// Full colour like macOS's default widget style (refs 15 / 27-gg-nc-widgets): a white (Dark: near-black) Calendar
// and Notes, a sky Weather card that follows the conditions, frosted Clock/System/Batteries cards, a full-bleed
// photo. dimmed = Golden Gate's desktop widgets while an app window is active (ref 27-Golden-Gate-Apperance-Style-
// Light): a translucent wallpaper-tinted glass over the wallpaper with white monochrome ink.
// preview = gallery thumbnail (same full-colour look over the sheet's colour).
Item {
    id: card
    property string kind
    property string size: "small"
    property int uid: -1
    property var config: ({})
    property url wallpaper
    property size screenSize: Qt.size(0, 0)
    property point screenPos   // top-left in screen coordinates (wallpaper tint)
    property bool preview: false
    property bool dimmed: false
    // The look on screen: follows `dimmed`, but cross-fades (a snapshot of the old look fades out over the new one)
    // instead of recolouring every glyph in one frame when a window comes to the front or the desktop is clicked.
    property bool dimNow: false
    property bool ready: false
    Component.onCompleted: { dimNow = dimmed; ready = true }
    onDimmedChanged: {
        if (!ready) return
        if (preview || editing || !visible) { snap.finish(); dimNow = dimmed; return }
        snap.finish()
        if (dimNow === dimmed) return
        snap.opacity = 1; snap.visible = true
        snap.scheduleUpdate(); snapFallback.restart()
    }
    property bool editing: false
    property bool atRest: false        // on the desktop, not moving or fading: its clocks tick outside the scene (ClockHands)
    readonly property bool ticksOutside: atRest && !editing && !preview && !snap.visible && dimNow === dimmed
    signal removeClicked()

    width: W.span(W.cols(size), Tokens.widgetsSmall, Tokens.widgetsGap)
    height: W.span(W.rows(size), Tokens.widgetsSmall, Tokens.widgetsGap)

    readonly property color under: preview || screenSize.width <= 0 ? Tokens.widgetSheetVeil
        : ShellState.imageColor(wallpaper, screenPos.x / screenSize.width, screenPos.y / screenSize.height,
                                width / screenSize.width, height / screenSize.height)
    readonly property bool weather: kind === "weather"
    readonly property bool photo: kind === "photos"
    readonly property bool solid: kind === "calendar" || kind === "notes" || kind === "worldclock"
    // the weather card's sky follows the current conditions (WeatherService.skyFor)
    readonly property string sky: weather && Weather.hasData ? Weather.current.sky : "clear"
    readonly property color skyTop: sky === "night" ? Tokens.widgetSkyNightTop : sky === "partly" ? Tokens.widgetSkyPartlyTop
        : sky === "cloudy" ? Tokens.widgetSkyCloudyTop : sky === "cloudyNight" ? Tokens.widgetSkyCloudyNightTop
        : sky === "rain" ? Tokens.widgetSkyRainTop : sky === "snow" ? Tokens.widgetSkySnowTop : Tokens.widgetWeatherTop
    readonly property color skyBottom: sky === "night" ? Tokens.widgetSkyNightBottom : sky === "partly" ? Tokens.widgetSkyPartlyBottom
        : sky === "cloudy" ? Tokens.widgetSkyCloudyBottom : sky === "cloudyNight" ? Tokens.widgetSkyCloudyNightBottom
        : sky === "rain" ? Tokens.widgetSkyRainBottom : sky === "snow" ? Tokens.widgetSkySnowBottom : Tokens.widgetWeatherBottom
    // dimmed glass: the wallpaper's hue under the card, more saturated and much darker, translucent
    readonly property color dimFill: Qt.hsla(Math.max(0, under.hslHue),
                                             Math.min(1, under.hslSaturation * Tokens.widgetsDimSatGain + Tokens.widgetsDimSatLift),
                                             Tokens.dark ? Tokens.widgetsDimLightnessDark : Tokens.widgetsDimLightnessLight,
                                             Tokens.dark ? Tokens.widgetsDimAlphaDark : Tokens.widgetsDimAlphaLight)

    // colours the content draws with (one place, so dimmed / full colour / Light / Dark stay consistent).
    // Exposed as a property: an id alone isn't reachable as card.look from the content components below.
    readonly property QtObject look: lookColours
    QtObject {
        id: lookColours
        readonly property bool dimmed: card.dimNow
        readonly property bool onColour: card.dimNow || card.weather || card.photo   // white ink
        readonly property color ink: onColour ? Tokens.widgetDimInk : Tokens.widgetInk
        readonly property color inkSecondary: onColour ? Tokens.widgetDimInkSecondary : Tokens.widgetInkSecondary
        readonly property color accent: card.dimNow ? Tokens.widgetDimInk : Tokens.widgetMonthLabel
        readonly property color today: card.dimNow ? Tokens.widgetDimToday : Tokens.widgetToday
        readonly property color todayInk: card.dimNow ? Tokens.widgetDimTodayInk : Tokens.widgetDimInk
        readonly property color ringTrack: card.dimNow ? Tokens.widgetDimRingTrack : Tokens.widgetRingTrack
    }

    Item {
        id: face
        anchors.fill: parent
        Rectangle {
            id: plate
            anchors.fill: parent
            radius: Tokens.widgetRadius
            color: card.dimNow ? card.dimFill
                 : card.solid ? Tokens.widgetCardSolid
                 : card.photo ? Tokens.widgetPhotoEmpty
                 : Qt.tint(Qt.rgba(card.under.r, card.under.g, card.under.b, 1), Tokens.widgetFrost)
            gradient: card.weather && !card.dimNow ? skyGradient : null
            Gradient {
                id: skyGradient
                GradientStop { position: 0; color: card.skyTop }
                GradientStop { position: 1; color: card.skyBottom }
            }
        }
        Loader {
            anchors.fill: parent
            anchors.margins: card.photo ? 0 : Tokens.widgetsPadding
            sourceComponent: card.kind === "calendar" ? calendar : card.kind === "clock" ? clock
                           : card.kind === "system" ? system : card.kind === "weather" ? weather
                           : card.kind === "batteries" ? batteries : card.kind === "notes" ? notes
                           : card.kind === "photos" ? photos : card.kind === "worldclock" ? worldclock
                           : card.kind === "nowplaying" ? nowplaying : null
        }
        Component { id: calendar; CalendarWidget { size: card.size; look: card.look } }
        Component { id: clock; ClockWidget { size: card.size; look: card.look; live: card.ticksOutside } }
        Component { id: system; SystemWidget { size: card.size; look: card.look; onDesktop: card.atRest } }
        Component { id: weather; WeatherWidget { size: card.size; look: card.look; preview: card.preview } }
        Component { id: batteries; BatteriesWidget { size: card.size; look: card.look; preview: card.preview } }
        Component { id: notes; NotesWidget { size: card.size; look: card.look; text: card.config ? card.config.text || "" : "" } }
        Component { id: worldclock; WorldClockWidget { size: card.size; look: card.look; config: card.config || ({}); live: card.ticksOutside } }
        Component { id: nowplaying; NowPlayingWidget { size: card.size; look: card.look; preview: card.preview } }
        Component { id: photos; PhotosWidget { size: card.size; look: card.look; slot: card.uid; preview: card.preview } }

        Rectangle {   // rim above the content (photos run to the edge)
            anchors.fill: parent
            radius: Tokens.widgetRadius
            color: "transparent"
            border.width: 1
            // glass edge: a light rim on tinted / coloured cards (ref 27-gg-nc-widgets), a hairline on white ones
            border.color: card.dimNow || card.weather ? Tokens.widgetDimRim : Tokens.widgetCardRim
        }
    }
    ShaderEffectSource {   // the look before `dimmed` changed
        id: snap
        anchors.fill: parent
        sourceItem: face
        live: false
        visible: false
        function finish() { snapFade.stop(); snapFallback.stop(); visible = false }
        function swap() {
            if (!visible || snapFade.running) return
            snapFallback.stop()
            card.dimNow = card.dimmed
            snapFade.restart()
        }
        onScheduledUpdateCompleted: swap()
        Timer { id: snapFallback; interval: Tokens.controlDuration; onTriggered: snap.swap() }   // nothing was drawn
        MotionAnimation { id: snapFade; target: snap; property: "opacity"; to: 0; role: "fade"; curve: "easeInOut"; onFinished: snap.visible = false }
    }

    RemoveBadge {   // fades in/out with edit mode instead of popping (macOS widgets don't jiggle)
        readonly property bool shown: card.editing && !card.preview
        opacity: shown ? 1 : 0
        visible: opacity > 0
        enabled: shown
        Behavior on opacity { MotionAnimation { role: "popover"; curve: "easeOut" } }
        onClicked: card.removeClicked()
    }
}
