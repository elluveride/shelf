import QtQuick
import ShelfKit

// System Settings pane icon: white glyph on a coloured squircle (Golden Gate sidebar, 20 pt).
Rectangle {
    id: icon
    property string symbol
    property string tint: "grey"
    property real size: Tokens.settingsIconSize
    readonly property color base: Tokens["settingsIcon" + tint.charAt(0).toUpperCase() + tint.slice(1)] || Tokens.settingsIconGrey
    // Icon & widget style: Clear is one grey, Tinted one colour, as in macOS 27's own sidebar
    readonly property string style: ShellSettings.iconStyle.split("-")[0]
    readonly property bool one: style === "clear" || style === "tinted"
    readonly property color hue: Tokens.accentPresets[ShellSettings.folderColor || ShellSettings.accentColor] && (ShellSettings.folderColor || ShellSettings.accentColor) !== "blue"
                                 ? Tokens.accentPresets[ShellSettings.folderColor || ShellSettings.accentColor].light : Tokens.iconStyleTint
    readonly property color tile: style === "clear" ? (Tokens.darkIcons ? Tokens.iconStyleTileDark : Tokens.iconStyleTile)
                                  : style === "tinted" ? (Tokens.darkIcons ? Qt.tint(Tokens.iconStyleTileDark, Qt.alpha(hue, Tokens.appIconTintedDark)) : hue) : base
    width: size; height: size
    radius: size * Tokens.settingsIconRadius / Tokens.settingsIconSize
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(icon.tile, 1.12) }
        GradientStop { position: 1; color: icon.tile }
    }
    border.width: Tokens.dark && (icon.one ? Tokens.darkIcons : icon.tint === "black") ? 1 : 0   // a dark tile on the dark sidebar
    border.color: Qt.rgba(1, 1, 1, 0.18)
    SFSymbol {
        anchors.centerIn: parent
        name: icon.symbol
        color: icon.style === "tinted" ? (Tokens.darkIcons ? icon.hue : Qt.tint(icon.hue, Qt.rgba(1, 1, 1, 0.85))) : "white"
        pointSize: Math.round(icon.size * 0.55)
    }
}
