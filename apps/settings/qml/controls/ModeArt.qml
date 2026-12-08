import QtQuick
import ShelfKit

// Light/Dark appearance thumbnail (Appearance pane, Setup Assistant): a tiny desktop with a swoosh wallpaper, a
// menu bar strip and a window with traffic lights. Drawn for the Settings tile size and scaled by k beyond it.
Item {
    id: art
    property bool dark
    readonly property real k: Math.max(1, width / Tokens.settingsModeTileWidth)
    Rectangle {
        anchors.fill: parent
        radius: 5 * art.k
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: art.dark ? "#1B2C8F" : "#9CC4F0" }
            GradientStop { position: 0.55; color: art.dark ? "#2F55D4" : "#4F8FE8" }
            GradientStop { position: 1; color: art.dark ? "#101858" : "#DCE9F8" }
        }
        border.width: 1
        border.color: Qt.rgba(0, 0, 0, 0.12)
    }
    Rectangle {
        x: 4 * art.k; y: 7 * art.k; width: parent.width * 0.52; height: 6 * art.k; radius: 2 * art.k
        color: art.dark ? "#2C66F0" : "#2F7BF5"
        border.width: 1; border.color: art.dark ? "#1D1D1F" : "white"
    }
    Rectangle {
        x: parent.width * 0.3; y: parent.height * 0.45
        width: parent.width * 0.66; height: parent.height * 0.5; radius: 4 * art.k
        color: art.dark ? "#1D1D1F" : "white"
        Row {
            x: 6 * art.k; anchors.verticalCenter: parent.verticalCenter; spacing: 3 * art.k
            Repeater {
                model: [Tokens.trafficClose, Tokens.trafficMinimize, Tokens.trafficZoom]
                Rectangle { required property color modelData; width: 5 * art.k; height: width; radius: width / 2; color: modelData }
            }
        }
    }
}
