import QtQuick
import ShelfKit

// System Settings pane icon: white glyph on a coloured squircle (Golden Gate sidebar, 20 pt).
Rectangle {
    id: icon
    property string symbol
    property string tint: "grey"
    property real size: Tokens.settingsIconSize
    readonly property color base: Tokens["settingsIcon" + tint.charAt(0).toUpperCase() + tint.slice(1)] || Tokens.settingsIconGrey
    width: size; height: size
    radius: size * Tokens.settingsIconRadius / Tokens.settingsIconSize
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(icon.base, 1.12) }
        GradientStop { position: 1; color: icon.base }
    }
    border.width: Tokens.dark && icon.tint === "black" ? 1 : 0
    border.color: Qt.rgba(1, 1, 1, 0.18)
    SFSymbol {
        anchors.centerIn: parent
        name: icon.symbol
        color: "white"
        pointSize: Math.round(icon.size * 0.55)
    }
}
