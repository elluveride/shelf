import QtQuick
import QtQuick.Window
import ShelfKit

// A weather condition glyph (WeatherService symbol names: sun.max.fill, cloud.sun.rain.fill, ...). Full colour =
// SF Symbols' multicolour palette (yellow sun and bolt, blue rain, cloud and moon in the ink); monochrome (dimmed
// desktop widgets) draws every layer in the ink.
Image {
    id: glyph
    property string name
    property color color: Tokens.labelPrimary
    property bool multicolor: true
    property real pointSize: Tokens.widgetsWeatherGlyph
    width: Math.round(pointSize * 1.25)
    height: width
    source: !name ? ""
          : multicolor ? AssetPaths.symbolPalette(name, color, Tokens.widgetWeatherSun, Tokens.widgetWeatherRain)
          : AssetPaths.symbol(name, color)
    sourceSize: Qt.size(width * Screen.devicePixelRatio * 2, height * Screen.devicePixelRatio * 2)
    fillMode: Image.PreserveAspectFit
    smooth: true
    cache: true
}
