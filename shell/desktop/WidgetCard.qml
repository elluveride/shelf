import QtQuick
import ShelfKit
import ShelfShell
import "Widgets.js" as W

// One widget: the card sized from its grid size, the kind's content, and the edit-mode Remove badge.
// Full colour like macOS's default widget style (refs 15 / 27-gg-nc-widgets): a white (Dark: near-black) Calendar
// with a red month label, a sky-gradient Weather, frosted Clock/System cards. dimmed = Golden Gate's monochrome
// desktop widgets while an app window is active: the wallpaper colour under the card, darkened, with white ink.
// preview = gallery thumbnail (same full-colour look over the sheet's colour).
Item {
    id: card
    property string kind
    property string size: "small"
    property url wallpaper
    property size screenSize: Qt.size(0, 0)
    property point screenPos   // top-left in screen coordinates (wallpaper tint)
    property bool preview: false
    property bool dimmed: false
    property bool editing: false
    signal removeClicked()

    width: W.span(W.cols(size), Tokens.widgetsSmall, Tokens.widgetsGap)
    height: W.span(W.rows(size), Tokens.widgetsSmall, Tokens.widgetsGap)

    readonly property color under: preview || screenSize.width <= 0 ? Tokens.widgetSheetVeil
        : ShellState.imageColor(wallpaper, screenPos.x / screenSize.width, screenPos.y / screenSize.height,
                                width / screenSize.width, height / screenSize.height)
    readonly property bool weather: kind === "weather"
    readonly property bool solid: kind === "calendar"

    // colours the content draws with (one place, so dimmed / full colour / Light / Dark stay consistent).
    // Exposed as a property: an id alone isn't reachable as card.look from the content components below.
    readonly property QtObject look: lookColours
    QtObject {
        id: lookColours
        readonly property bool dimmed: card.dimmed
        readonly property color ink: card.dimmed || card.weather ? Tokens.widgetDimInk : Tokens.widgetInk
        readonly property color inkSecondary: card.dimmed || card.weather ? Tokens.widgetDimInkSecondary : Tokens.widgetInkSecondary
        readonly property color accent: card.dimmed ? Tokens.widgetDimInk : Tokens.widgetMonthLabel
        readonly property color today: card.dimmed ? Tokens.widgetDimToday : Tokens.widgetToday
        readonly property color todayInk: card.dimmed ? Tokens.widgetDimTodayInk : Tokens.widgetDimInk
        readonly property color ringTrack: card.dimmed ? Tokens.widgetDimRingTrack : Tokens.widgetRingTrack
    }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.widgetRadius
        color: card.dimmed ? Qt.rgba(card.under.r * Tokens.widgetsDimTintR, card.under.g * Tokens.widgetsDimTintG,
                                     card.under.b * Tokens.widgetsDimTintB, Tokens.widgetsDimAlpha)
             : card.solid ? Tokens.widgetCardSolid
             : Qt.tint(Qt.rgba(card.under.r, card.under.g, card.under.b, 1), Tokens.widgetFrost)
        gradient: card.weather && !card.dimmed ? sky : null
        border.width: 1
        border.color: card.dimmed ? Tokens.widgetDimRim : Tokens.widgetCardRim
        Gradient {
            id: sky
            GradientStop { position: 0; color: Tokens.widgetWeatherTop }
            GradientStop { position: 1; color: Tokens.widgetWeatherBottom }
        }
    }
    Loader {
        anchors.fill: parent
        anchors.margins: Tokens.widgetsPadding
        sourceComponent: card.kind === "calendar" ? calendar : card.kind === "clock" ? clock
                       : card.kind === "system" ? system : card.kind === "weather" ? weather : null
    }
    Component { id: calendar; CalendarWidget { size: card.size; look: card.look } }
    Component { id: clock; ClockWidget { size: card.size; look: card.look } }
    Component { id: system; SystemWidget { size: card.size; look: card.look } }
    Component { id: weather; WeatherWidget { size: card.size; look: card.look } }

    RemoveBadge {
        visible: card.editing && !card.preview
        onClicked: card.removeClicked()
    }
}
