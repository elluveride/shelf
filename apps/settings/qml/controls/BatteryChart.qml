import QtQuick
import ShelfKit
import ShelfSettings

// Battery > Last 24 Hours (the level, a bar per quarter of an hour, charging times marked below) and Last 10 Days (how much of a
// full battery each day took)
Item {
    id: chart
    property bool daily: false
    readonly property var bars: daily ? BatteryHistory.days : BatteryHistory.levels
    readonly property real most: daily ? Math.max(100, ...BatteryHistory.days.map((d) => Math.ceil(d.used / 50) * 50)) : 100
    readonly property color green: Tokens.dark ? Tokens.accentPresets.green.dark : Tokens.accentPresets.green.light
    readonly property real plotW: width - Tokens.settingsBatteryChartAxis
    readonly property real step: plotW / Math.max(1, bars.length)
    implicitHeight: Tokens.settingsBatteryChartHeight + Tokens.settingsBatteryChartFoot
    Accessible.role: Accessible.Chart
    Accessible.name: {
        const known = bars.filter((b) => (daily ? b.used : b.level) >= 0)
        if (daily) return qsTr("Battery usage of the last 10 days") + known.map((d) => ", " + Qt.formatDate(d.date, "ddd") + " " + Math.round(d.used) + "%").join("")
        const l = known.map((b) => b.level)
        return l.length ? qsTr("Battery level of the last 24 hours, between %1% and %2%").arg(Math.round(Math.min(...l))).arg(Math.round(Math.max(...l)))
                        : qsTr("Battery level of the last 24 hours")
    }

    Repeater {   // 0, half, top
        model: 3
        Item {
            id: line
            required property int index
            y: Tokens.settingsBatteryChartHeight * index / 2
            width: chart.width
            Rectangle { width: chart.plotW; height: 1; color: Tokens.separator }
            Text {
                anchors { right: parent.right; verticalCenter: parent.top }
                text: Math.round(chart.most * (2 - line.index) / 2) + "%"
                font: Tokens.captionFont; color: Tokens.labelSecondary
            }
        }
    }
    Repeater {
        model: chart.bars
        Item {
            id: bar
            required property var modelData
            required property int index
            readonly property real value: chart.daily ? modelData.used : modelData.level
            x: index * chart.step
            width: chart.step; height: Tokens.settingsBatteryChartHeight
            Rectangle {
                visible: bar.value > 0
                width: chart.daily ? parent.width * 0.6 : Math.max(1, parent.width - 1)
                x: (parent.width - width) / 2
                height: parent.height * Math.min(1, bar.value / chart.most)
                y: parent.height - height
                topLeftRadius: Math.min(width / 2, chart.daily ? Tokens.settingsSegmentRadius / 2 : 1); topRightRadius: topLeftRadius
                color: !chart.daily && bar.value <= 20 && !bar.modelData.charging ? Tokens.trafficClose : chart.green
            }
            Rectangle {   // on the charger
                visible: !chart.daily && bar.modelData.charging
                y: parent.height + 3
                width: parent.width + 0.5; height: 3
                color: chart.green
            }
            Text {
                visible: chart.daily
                anchors { horizontalCenter: parent.horizontalCenter; top: parent.bottom; topMargin: 8 }
                text: chart.daily ? Qt.formatDate(bar.modelData.date, "ddd").charAt(0) : ""
                font: Tokens.captionFont; color: Tokens.labelSecondary
            }
        }
    }
    Repeater {   // every six hours, on the hour
        model: chart.daily ? 0 : 4
        Text {
            required property int index
            readonly property date at: { const d = new Date(BatteryHistory.end); d.setMinutes(0, 0, 0); d.setHours(d.getHours() - d.getHours() % 6 - 6 * index); return d }
            readonly property real middle: chart.plotW * (1 - (BatteryHistory.end - at) / 86400000)
            x: Math.max(0, Math.min(chart.plotW - width, middle - width / 2))
            y: Tokens.settingsBatteryChartHeight + 8
            text: Qt.formatTime(at, ShellSettings.clock24h ? "HH:mm" : "h AP")
            font: Tokens.captionFont; color: Tokens.labelSecondary
        }
    }
}
