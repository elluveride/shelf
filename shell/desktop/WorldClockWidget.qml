import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// World Clock widget (macOS Clock > World Clock). Cities come from the widget's config ("cities": [{name, zone}],
// picked in its Edit "World Clock" sheet; unset = Cupertino, Tokyo, Sydney, Paris). Times and offsets are computed
// with Qt time zones (WorldClock.info). Dials are white by day and black by night, like macOS.
// small = one dial with the city code inside, the city and its offset under it; medium = four dials with city and
// offset; large = a list: dial, city, day + offset, digital time.
Item {
    id: wc
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property var config: ({})
    readonly property var cities: WorldClock.citiesFrom(config ? config.cities : undefined)
    property bool live: false        // at rest on the desktop: ClockHands draws the hands
    property int dialsLive: 0        // how many do; the rest of the widget changes once a minute
    property int tick: 0
    Timer { interval: 1000; running: wc.Window.visibility !== Window.Hidden && wc.size !== "large"
                                   && wc.dialsLive < (wc.size === "small" ? 1 : Math.min(4, wc.cities.length)); repeat: true; triggeredOnStart: true; onTriggered: wc.tick++ }
    readonly property var infos: { const t = [wc.tick, MinuteClock.now]; return wc.cities.map((c) => Object.assign({ name: c.name, zone: c.zone, at: t }, WorldClock.info(c.zone))) }

    function code(name) { return (name || "").replace(/[^A-Za-zÀ-ÿ]/g, "").slice(0, 3).toUpperCase() }
    function faceFor(i) { return wc.look.dimmed ? Tokens.widgetDimRingTrack : i.daytime ? Tokens.widgetClockDayFace : Tokens.widgetClockNightFace }
    function inkFor(i) { return wc.look.dimmed ? wc.look.ink : i.daytime ? Tokens.widgetClockDayInk : Tokens.widgetClockNightInk }
    function secondFor(i) { return wc.look.dimmed ? wc.look.ink : Tokens.widgetClockSecond }
    function offsetLine(i) { return i.day + ", " + i.offset }

    // ---- small: one dial
    Column {
        visible: wc.size === "small"
        anchors.fill: parent
        spacing: Tokens.widgetsWeatherLineGap * 2
        readonly property var info: wc.infos.length ? wc.infos[0] : ({})
        AnalogClock {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.height - cityLine.height - offsetLabel.height - 2 * parent.spacing
            hours: parent.info.hours || 0; minutes: parent.info.minutes || 0; seconds: parent.info.seconds || 0
            faceColor: wc.faceFor(parent.info); inkColor: wc.inkFor(parent.info); secondColor: wc.secondFor(parent.info)
            label: wc.code(parent.info.name)
            live: wc.live && wc.size === "small"; zone: parent.info.zone || ""
            onHandsShownChanged: wc.dialsLive += handsShown ? 1 : -1
        }
        Text {
            id: cityLine
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: parent.info.name || ""
            font: Tokens.caption1StyleEmphasizedFont
            color: wc.look.ink
        }
        Text {
            id: offsetLabel
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: parent.info.valid ? wc.offsetLine(parent.info) : ""
            font: Tokens.caption2StyleFont
            color: wc.look.inkSecondary
        }
    }

    // ---- medium: four dials
    Row {
        visible: wc.size === "medium"
        anchors.fill: parent
        Repeater {
            // by index: a list model would rebuild every dial each second
            model: wc.size === "medium" ? Math.min(4, wc.cities.length) : 0
            Column {
                required property int index
                readonly property var modelData: wc.infos[index] || ({ name: "" })
                width: wc.width / Math.max(1, Math.min(4, wc.infos.length))
                anchors.verticalCenter: parent.verticalCenter
                spacing: Tokens.widgetsWeatherLineGap * 2
                AnalogClock {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Tokens.widgetsWorldClockMediumFace
                    hours: modelData.hours || 0; minutes: modelData.minutes || 0; seconds: modelData.seconds || 0
                    faceColor: wc.faceFor(modelData); inkColor: wc.inkFor(modelData); secondColor: wc.secondFor(modelData)
                    live: wc.live; zone: modelData.zone || ""
                    onHandsShownChanged: wc.dialsLive += handsShown ? 1 : -1
                    Component.onDestruction: if (handsShown) wc.dialsLive -= 1
                }
                Item { width: 1; height: Tokens.widgetsWeatherLineGap * 4 }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: modelData.name
                    font: Tokens.caption1StyleEmphasizedFont
                    color: wc.look.ink
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: modelData.valid ? modelData.offset : ""
                    font: Tokens.caption2StyleFont
                    color: wc.look.inkSecondary
                }
            }
        }
    }

    // ---- large: rows
    Column {
        visible: wc.size === "large"
        anchors.fill: parent
        Repeater {
            model: wc.size === "large" ? wc.cities.length : 0
            Item {
                id: row
                required property int index
                readonly property var modelData: wc.infos[index] || ({ name: "" })
                width: wc.width
                height: Tokens.widgetsWorldClockRow
                Rectangle {   // hairline between rows
                    visible: row.index > 0
                    width: parent.width; height: 1
                    color: wc.look.dimmed ? Tokens.widgetDimRingTrack : Tokens.separator
                }
                AnalogClock {
                    id: rowDial
                    anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.widgetsWorldClockRowFace
                    secondHand: false
                    hours: row.modelData.hours || 0; minutes: row.modelData.minutes || 0
                    faceColor: wc.faceFor(row.modelData); inkColor: wc.inkFor(row.modelData)
                }
                Column {
                    anchors { left: rowDial.right; leftMargin: Tokens.widgetsPadding * 0.75; right: digital.left; rightMargin: 6
                              verticalCenter: parent.verticalCenter }
                    Text { width: parent.width; elide: Text.ElideRight; text: row.modelData.name
                           font: Tokens.headlineStyleFont; color: wc.look.ink }
                    Text { width: parent.width; elide: Text.ElideRight; text: row.modelData.valid ? wc.offsetLine(row.modelData) : ""
                           font: Tokens.caption1StyleFont; color: wc.look.inkSecondary }
                }
                Row {
                    id: digital
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text { text: row.modelData.time || ""; font: Tokens.title2StyleFont; color: wc.look.ink }
                    Text { anchors.baseline: parent.children[0].baseline; text: row.modelData.ampm || ""
                           font: Tokens.caption1StyleEmphasizedFont; color: wc.look.inkSecondary }
                }
            }
        }
    }
}
