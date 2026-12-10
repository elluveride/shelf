import QtQuick
import ShelfKit
import ShelfShell

// Weather widget content (macOS Weather widget, refs 15 / 27-gg-nc-widgets): city, temperature, condition glyph,
// condition and today's high/low. medium adds the next hours (top-right conditions, hourly row); large adds the
// week (day, glyph, low, range bar, high). Data: WeatherService (Open-Meteo) for the city set in Edit "Weather".
// Without a location it asks for one (clicking the widget opens the editor); offline it keeps the cached forecast
// and says when it was updated. Gallery previews without data show a sample forecast.
Item {
    id: wx
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property bool preview: false
    Component.onCompleted: if (!preview) Weather.acquire()
    Component.onDestruction: if (!preview) Weather.release()

    readonly property bool live: Weather.hasData
    readonly property bool sample: preview && !live
    readonly property bool multicolor: !look.dimmed
    readonly property var cur: live ? Weather.current
        : { temp: 72, symbol: "sun.max.fill", condition: "Sunny", high: 76, low: 55 }
    readonly property var hours: live ? Weather.hourly
        : [["Now", 72, "sun.max.fill"], ["11 AM", 73, "sun.max.fill"], ["12 PM", 75, "cloud.sun.fill"],
           ["1 PM", 76, "cloud.sun.fill"], ["2 PM", 76, "sun.max.fill"], ["3 PM", 75, "sun.max.fill"]]
           .map(h => ({ label: h[0], temp: h[1], symbol: h[2] }))
    readonly property var days: live ? Weather.daily
        : [["Today", 55, 76, "sun.max.fill"], ["Fri", 54, 74, "cloud.sun.fill"], ["Sat", 51, 70, "cloud.fill"],
           ["Sun", 49, 66, "cloud.rain.fill"], ["Mon", 50, 68, "cloud.sun.fill"], ["Tue", 53, 72, "sun.max.fill"]]
           .map(d => ({ label: d[0], low: d[1], high: d[2], symbol: d[3] }))
    readonly property real weekLow: live ? Weather.weekLow : 49
    readonly property real weekHigh: live ? Weather.weekHigh : 76
    readonly property bool hasNumbers: live || sample
    readonly property string city: live || Weather.hasLocation ? Weather.city : sample ? "Cupertino" : "Weather"
    readonly property string conditionText: !hasNumbers
        ? (!Weather.hasLocation ? "Choose a Location" : Weather.loading ? "Updating\u2026" : "Weather Unavailable")
        : Weather.stale && live ? "Updated " + Qt.formatTime(Weather.updated, Qt.locale().timeFormat(Locale.ShortFormat))
        : cur.condition
    readonly property string highLow: hasNumbers ? "H:" + cur.high + "\u00b0 L:" + cur.low + "\u00b0"
        : !Weather.hasLocation ? "Click to set up" : ""
    readonly property string glyph: hasNumbers ? cur.symbol : !Weather.hasLocation ? "location.fill" : "cloud.fill"

    // ---- top-left: city + temperature (all sizes)
    Text {
        id: cityText
        width: wx.size === "small" ? parent.width : parent.width * 0.6
        text: wx.city
        elide: Text.ElideRight
        font: Tokens.widgetCityFont
        color: wx.look.ink
    }
    Text {
        id: tempText
        anchors.top: cityText.bottom
        anchors.topMargin: Tokens.widgetsWeatherTempTop
        text: wx.hasNumbers ? wx.cur.temp + "\u00b0" : "--"
        font: Tokens.widgetTempFont
        color: wx.look.ink
    }

    // ---- small: glyph, condition, high/low at the bottom
    Column {
        visible: wx.size === "small"
        anchors.bottom: parent.bottom
        width: parent.width
        spacing: Tokens.widgetsWeatherLineGap
        WeatherGlyph { name: wx.glyph; color: wx.look.ink; multicolor: wx.multicolor }
        Text { width: parent.width; elide: Text.ElideRight; text: wx.conditionText; font: Tokens.widgetCaptionFont; color: wx.look.ink }
        Text { width: parent.width; elide: Text.ElideRight; text: wx.highLow; font: Tokens.widgetCaptionFont; color: wx.look.ink
               visible: text !== "" }
    }

    // ---- medium / large: conditions top-right
    WeatherGlyph {
        visible: wx.size !== "small"
        anchors.right: parent.right
        name: wx.glyph; color: wx.look.ink; multicolor: wx.multicolor
    }
    Column {
        visible: wx.size !== "small"
        anchors { right: parent.right; bottom: tempText.baseline }
        width: parent.width * 0.45
        Text { width: parent.width; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight
               text: wx.conditionText; font: Tokens.widgetCaptionFont; color: wx.look.ink }
        Text { width: parent.width; horizontalAlignment: Text.AlignRight; text: wx.highLow; visible: text !== ""
               font: Tokens.widgetCaptionFont; color: wx.look.ink }
    }

    // ---- medium / large: the next six hours (first column flush left, last flush right, like macOS)
    Item {
        id: hourRow
        visible: wx.size !== "small" && wx.hasNumbers
        width: parent.width
        height: childrenRect.height
        y: wx.size === "medium" ? parent.height - height : tempText.y + tempText.height + Tokens.widgetsWeatherHourGap
        readonly property real colWidth: Tokens.widgetsWeatherBarWidth / 2
        Repeater {
            model: wx.hours
            Column {
                required property var modelData
                required property int index
                width: hourRow.colWidth
                x: wx.hours.length > 1 ? index * (hourRow.width - width) / (wx.hours.length - 1) : 0
                spacing: Tokens.widgetsWeatherHourGap
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.label
                       font: Tokens.widgetHourFont; color: wx.look.ink }
                WeatherGlyph { anchors.horizontalCenter: parent.horizontalCenter; name: modelData.symbol
                               pointSize: Tokens.widgetsWeatherHourGlyph; color: wx.look.ink; multicolor: wx.multicolor }
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.temp + "\u00b0"
                       font: Tokens.widgetCaptionFont; color: wx.look.ink }
            }
        }
    }
    Text {   // medium / large without a forecast: what to do
        visible: wx.size !== "small" && !wx.hasNumbers
        anchors.bottom: parent.bottom
        width: parent.width
        wrapMode: Text.Wrap
        text: !Weather.hasLocation ? "Click the widget, or Control-click it and choose Edit \u201cWeather\u201d, to pick a city."
            : Weather.error !== "" ? Weather.error : ""
        font: Tokens.widgetCaptionFont
        color: wx.look.inkSecondary
    }

    // ---- large: the week
    Rectangle {   // hairline between hours and days
        id: weekRule
        visible: wx.size === "large" && wx.hasNumbers
        y: hourRow.y + hourRow.height + Tokens.widgetsWeatherHourGap * 2
        width: parent.width; height: 1
        color: wx.look.ringTrack
    }
    Column {
        visible: wx.size === "large" && wx.hasNumbers
        y: weekRule.y + Tokens.widgetsWeatherHourGap
        width: parent.width
        readonly property int rows: Math.max(0, Math.min(wx.days.length, Math.floor((wx.height - y) / Tokens.widgetsWeatherDayRow)))
        Repeater {
            model: wx.days.slice(0, parent.rows)
            Item {
                required property var modelData
                width: parent.width; height: Tokens.widgetsWeatherDayRow
                readonly property real span: Math.max(1, wx.weekHigh - wx.weekLow)
                Text { anchors.verticalCenter: parent.verticalCenter; width: Tokens.widgetsWeatherDayLabel
                       text: modelData.label; font: Tokens.widgetCaptionFont; color: wx.look.ink }
                WeatherGlyph { x: Tokens.widgetsWeatherDayLabel; anchors.verticalCenter: parent.verticalCenter
                               name: modelData.symbol; pointSize: Tokens.widgetsWeatherDayGlyph
                               color: wx.look.ink; multicolor: wx.multicolor }
                Text { id: hiText; anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                       text: modelData.high + "\u00b0"; font: Tokens.widgetCaptionFont; color: wx.look.ink }
                Rectangle {   // range bar track
                    id: track
                    anchors { right: hiText.left; rightMargin: Tokens.widgetsWeatherHourGap; verticalCenter: parent.verticalCenter }
                    width: Tokens.widgetsWeatherBarWidth; height: Tokens.widgetsWeatherBarHeight; radius: height / 2
                    color: wx.look.dimmed ? wx.look.ringTrack : Tokens.widgetWeatherBarTrack
                    Rectangle {   // this day's low..high on the week's scale, cool -> warm
                        x: (modelData.low - wx.weekLow) / parent.parent.span * parent.width
                        width: Math.max(height, (modelData.high - modelData.low) / parent.parent.span * parent.width)
                        height: parent.height; radius: height / 2
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: wx.look.dimmed ? wx.look.ink : Tokens.widgetWeatherBarCool }
                            GradientStop { position: 0.5; color: wx.look.dimmed ? wx.look.ink : Tokens.widgetWeatherBarMild }
                            GradientStop { position: 1; color: wx.look.dimmed ? wx.look.ink : Tokens.widgetWeatherBarWarm }
                        }
                    }
                }
                Text { anchors { right: track.left; rightMargin: Tokens.widgetsWeatherHourGap; verticalCenter: parent.verticalCenter }
                       text: modelData.low + "\u00b0"; font: Tokens.widgetCaptionFont; color: wx.look.inkSecondary }
            }
        }
    }
}
