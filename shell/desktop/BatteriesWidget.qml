import QtQuick
import QtQuick.Shapes
import ShelfKit
import ShelfShell

// Batteries widget (macOS Batteries): this computer's battery and connected Bluetooth / wireless devices from
// UPower. small = 2 x 2 rings with the device glyph inside; medium = four rings with the level underneath;
// large = a list (glyph, name, level, bar). A charging device gets a bolt; 20 % and below turns red. Empty slots
// stay as plain tracks, like macOS when fewer devices are connected.
Item {
    id: bat
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property bool preview: false
    Component.onCompleted: if (!preview) Batteries.acquire()
    Component.onDestruction: if (!preview) Batteries.release()

    // gallery: a sample set (macOS's gallery shows the Mac + its devices)
    readonly property var devices: preview && Batteries.devices.length === 0
        ? [{ name: "MacBook", glyph: "laptopcomputer", percent: 82, charging: true },
           { name: "Headphones", glyph: "headphones", percent: 64, charging: false },
           { name: "Mouse", glyph: "computermouse", percent: 18, charging: false }]
        : Batteries.devices
    function levelColor(d) {
        if (bat.look.dimmed) return bat.look.ink
        return d.percent <= 20 && !d.charging ? Tokens.widgetBatteryLow : Tokens.widgetBatteryLevel
    }

    component Ring: Item {
        id: ring
        property var device: null
        readonly property real thickness: Math.max(3, width * Tokens.widgetsBatteryRing)
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {   // track
                strokeColor: bat.look.ringTrack; strokeWidth: ring.thickness; fillColor: "transparent"
                PathAngleArc { centerX: ring.width / 2; centerY: ring.height / 2
                               radiusX: (ring.width - ring.thickness) / 2; radiusY: radiusX; startAngle: 0; sweepAngle: 360 }
            }
            ShapePath {
                strokeColor: ring.device ? bat.levelColor(ring.device) : "transparent"
                strokeWidth: ring.thickness; fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc { centerX: ring.width / 2; centerY: ring.height / 2
                               radiusX: (ring.width - ring.thickness) / 2; radiusY: radiusX
                               startAngle: -90; sweepAngle: ring.device ? Math.max(1, ring.device.percent) * 3.6 : 0 }
            }
        }
        SFSymbol {
            visible: ring.device !== null
            anchors.centerIn: parent
            name: ring.device ? ring.device.glyph : ""
            pointSize: ring.width * 0.3
            color: bat.look.ink
        }
        Rectangle {   // charging badge on the ring's top edge
            visible: ring.device !== null && ring.device.charging
            anchors.horizontalCenter: parent.horizontalCenter
            y: ring.thickness / 2 - height / 2
            width: ring.thickness * 2.4; height: width; radius: width / 2
            color: bat.look.dimmed ? "transparent" : Tokens.widgetBatteryLevel
            SFSymbol { anchors.centerIn: parent; name: "bolt.fill"; pointSize: parent.width * 0.55; color: bat.look.dimmed ? bat.look.ink : Tokens.widgetDimInk }
        }
    }

    Grid {   // small
        visible: bat.size === "small"
        anchors.centerIn: parent
        columns: 2
        spacing: Tokens.widgetsGap / 2
        Repeater {
            model: 4
            Ring {
                required property int index
                width: (bat.width - Tokens.widgetsGap / 2) / 2; height: width
                device: bat.devices[index] || null
            }
        }
    }

    Row {   // medium
        visible: bat.size === "medium"
        anchors.verticalCenter: parent.verticalCenter
        spacing: Tokens.widgetsGap
        Repeater {
            model: 4
            Column {
                required property int index
                readonly property var device: bat.devices[index] || null
                spacing: Tokens.widgetsWeatherHourGap
                Ring {
                    width: (bat.width - 3 * Tokens.widgetsGap) / 4; height: width
                    device: parent.device
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: parent.device ? parent.device.percent + "%" : " "
                    font: Tokens.widgetCaptionFont
                    color: bat.look.ink
                }
            }
        }
    }

    Column {   // large: a list
        visible: bat.size === "large"
        width: parent.width
        spacing: Tokens.widgetsWeatherHourGap
        Repeater {
            model: bat.devices.slice(0, 6)
            Item {
                required property var modelData
                width: parent.width
                height: Tokens.widgetsEditorRow
                SFSymbol {
                    id: g
                    anchors.verticalCenter: parent.verticalCenter
                    name: modelData.glyph; pointSize: Tokens.widgetsWeatherDayGlyph; color: bat.look.ink
                }
                Text {
                    anchors { left: g.right; leftMargin: Tokens.widgetsWeatherHourGap; right: pct.left; verticalCenter: parent.verticalCenter }
                    text: modelData.name; elide: Text.ElideRight
                    font: Tokens.widgetCaptionFont; color: bat.look.ink
                }
                Row {
                    id: pct
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    SFSymbol { visible: modelData.charging; name: "bolt.fill"; pointSize: Tokens.widgetsWeatherBarWidth / 8; color: bat.look.ink
                               anchors.verticalCenter: parent.verticalCenter }
                    Text { text: modelData.percent + "%"; font: Tokens.widgetCaptionFont; color: bat.look.ink }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width; height: Tokens.widgetsWeatherBarHeight; radius: height / 2
                    color: bat.look.ringTrack
                    Rectangle {
                        width: parent.width * modelData.percent / 100; height: parent.height; radius: height / 2
                        color: bat.levelColor(modelData)
                    }
                }
            }
        }
    }
    Text {
        visible: bat.size !== "small" && bat.devices.length === 0
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        text: Batteries.available ? "No devices with batteries" : "Battery information unavailable"
        font: Tokens.widgetCaptionFont
        color: bat.look.inkSecondary
    }
}
