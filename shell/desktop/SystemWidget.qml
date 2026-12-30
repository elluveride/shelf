import QtQuick
import QtQuick.Shapes
import ShelfKit
import ShelfShell

// System widget (in the style of macOS's Batteries widget): rings for processor and memory use (/proc/stat,
// /proc/meminfo via SystemStats) and the battery when there is one. medium adds captions and uptime/load.
Item {
    id: sys
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property bool onDesktop: false
    // nothing is read, and the desktop isn't drawn again every two seconds, while nobody can see it
    SeenArea { id: spot; anchors.fill: parent; onDesktop: sys.onDesktop }
    readonly property bool watching: spot.seen
    onWatchingChanged: watching ? SystemStats.acquire() : SystemStats.release()
    Component.onDestruction: if (watching) SystemStats.release()

    function whole(v) { return Math.round(v * 100) / 100 }   // the ring moves when its number does
    function pct(v) { return Math.round(v * 100) + "%" }
    function uptimeText(s) {
        const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60)
        return d > 0 ? d + "d " + h + "h" : h > 0 ? h + "h " + m + "m" : m + "m"
    }
    readonly property var rings: {
        const r = [{ label: "CPU", value: whole(SystemStats.cpu), color: Tokens.widgetRingCpu, text: pct(SystemStats.cpu),
                     caption: "Processor" },
                   { label: "MEM", value: whole(SystemStats.memory), color: Tokens.widgetRingMemory, text: pct(SystemStats.memory),
                     caption: SystemStats.memUsedGB.toFixed(1) + " of " + Math.round(SystemStats.memTotalGB) + " GB" }]
        if (SystemStatus.hasBattery)
            r.push({ label: "BAT", value: SystemStatus.batteryPercent / 100, color: Tokens.widgetRingBattery,
                     text: SystemStatus.batteryPercent + "%", caption: SystemStatus.charging ? "Charging" : "Battery" })
        return r
    }

    component Ring: Item {
        id: ring
        property real value: 0
        property color tint: sys.look.ink
        property string label
        property string text
        property real thickness: Math.max(4, width * 0.09)
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {   // track
                strokeColor: sys.look.ringTrack; strokeWidth: ring.thickness; fillColor: "transparent"
                PathAngleArc { centerX: ring.width / 2; centerY: ring.height / 2
                               radiusX: (ring.width - ring.thickness) / 2; radiusY: radiusX; startAngle: 0; sweepAngle: 360 }
            }
            ShapePath {
                strokeColor: ring.label ? ring.tint : "transparent"; strokeWidth: ring.thickness; fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc { centerX: ring.width / 2; centerY: ring.height / 2
                               radiusX: (ring.width - ring.thickness) / 2; radiusY: radiusX
                               startAngle: -90; sweepAngle: Math.max(0.5, Math.min(1, ring.value) * 360) }   // at 0 a dot, half a degree
            }
        }
        Column {
            anchors.centerIn: parent
            visible: ring.label !== ""
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: ring.label; font: Tokens.caption2StyleEmphasizedFont; color: sys.look.inkSecondary }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: ring.text; font: Tokens.caption1StyleEmphasizedFont; color: sys.look.ink }
        }
    }

    Grid {   // small: 2 x 2 rings; slots without data stay empty tracks (like Batteries)
        visible: sys.size === "small"
        anchors.centerIn: parent
        columns: 2
        spacing: Tokens.widgetsGap / 2
        Repeater {
            model: sys.size === "small" ? 4 : 0
            Ring {
                required property int index
                readonly property var d: sys.rings[index] || null
                width: (sys.width - Tokens.widgetsGap / 2) / 2; height: width
                value: d ? d.value : 0; tint: d ? d.color : sys.look.ink; label: d ? d.label : ""; text: d ? d.text : ""
            }
        }
    }

    Row {   // medium: rings with captions, then uptime / load
        visible: sys.size === "medium"
        anchors.fill: parent
        spacing: Tokens.widgetsGap
        Repeater {
            model: sys.size === "medium" ? sys.rings.length : 0   // not the list: every new reading would build all of it again
            Column {
                required property int index
                readonly property var modelData: sys.rings[index] || ({ value: 0, color: sys.look.ink, label: "", text: "", caption: "" })
                spacing: 6
                Ring {
                    width: Math.min(sys.height - 34, (sys.width - 90) / sys.rings.length - Tokens.widgetsGap); height: width
                    value: modelData.value; tint: modelData.color; label: modelData.label; text: modelData.text
                }
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.caption; font: Tokens.caption2StyleEmphasizedFont; color: sys.look.inkSecondary }
            }
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            Text { text: "Up " + sys.uptimeText(SystemStats.uptime); font: Tokens.headlineStyleFont; color: sys.look.ink }
            Text { text: "Load " + SystemStats.load1.toFixed(2); font: Tokens.caption1StyleEmphasizedFont; color: sys.look.inkSecondary }
        }
    }
}
