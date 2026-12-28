import QtQuick
import ShelfKit

// The sky behind a weather card (the Weather widget, Jarvis' card): WeatherService.skyFor's name -> colours, top to bottom.
Gradient {
    id: g
    property string sky: "clear"
    readonly property color top: sky === "night" ? Tokens.widgetSkyNightTop : sky === "partly" ? Tokens.widgetSkyPartlyTop
        : sky === "cloudy" ? Tokens.widgetSkyCloudyTop : sky === "cloudyNight" ? Tokens.widgetSkyCloudyNightTop
        : sky === "rain" ? Tokens.widgetSkyRainTop : sky === "snow" ? Tokens.widgetSkySnowTop : Tokens.widgetWeatherTop
    readonly property color bottom: sky === "night" ? Tokens.widgetSkyNightBottom : sky === "partly" ? Tokens.widgetSkyPartlyBottom
        : sky === "cloudy" ? Tokens.widgetSkyCloudyBottom : sky === "cloudyNight" ? Tokens.widgetSkyCloudyNightBottom
        : sky === "rain" ? Tokens.widgetSkyRainBottom : sky === "snow" ? Tokens.widgetSkySnowBottom : Tokens.widgetWeatherBottom
    GradientStop { position: 0; color: g.top }
    GradientStop { position: 1; color: g.bottom }
}
