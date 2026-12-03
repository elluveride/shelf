import QtQuick
import ShelfKit
import ShelfShell
import "Widgets.js" as W

// One widget: the Golden Gate dimmed card (the wallpaper colour under it, darkened, with a soft rim) sized from
// its grid size, the kind's content, and the edit-mode Remove badge. preview = gallery thumbnail (neutral tint).
Item {
    id: card
    property string kind
    property string size: "small"
    property url wallpaper
    property size screenSize: Qt.size(0, 0)
    property point screenPos   // top-left in screen coordinates (wallpaper tint)
    property bool preview: false
    property bool editing: false
    signal removeClicked()

    width: W.span(W.cols(size), Tokens.widgetsSmall, Tokens.widgetsGap)
    height: W.span(W.rows(size), Tokens.widgetsSmall, Tokens.widgetsGap)

    readonly property color under: preview || screenSize.width <= 0 ? Tokens.widgetPreviewTint
        : ShellState.imageColor(wallpaper, screenPos.x / screenSize.width, screenPos.y / screenSize.height,
                                width / screenSize.width, height / screenSize.height)
    Rectangle {
        anchors.fill: parent
        radius: Tokens.widgetRadius
        color: card.preview ? Tokens.widgetPreviewTint
                            : Qt.rgba(card.under.r * 0.55, card.under.g * 0.45, card.under.b * 0.34, 0.62)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.18)
    }
    Loader {
        anchors.fill: parent
        anchors.margins: Tokens.widgetsPadding
        sourceComponent: card.kind === "calendar" ? calendar : card.kind === "clock" ? clock
                       : card.kind === "system" ? system : card.kind === "weather" ? weather : null
    }
    Component { id: calendar; CalendarWidget { size: card.size } }
    Component { id: clock; ClockWidget { size: card.size } }
    Component { id: system; SystemWidget { size: card.size } }
    Component { id: weather; WeatherWidget { size: card.size } }

    RemoveBadge {
        visible: card.editing && !card.preview
        onClicked: card.removeClicked()
    }
}
