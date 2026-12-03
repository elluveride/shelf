import QtQuick
import ShelfKit
import ShelfSettings

// Displays: every screen the compositor reports (read-only), brightness through brightnessctl when present.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property bool canDim: SystemInfo.hasProgram("brightnessctl")
    property real brightness: 0.7
    Component.onCompleted: if (canDim) SystemInfo.run("brightnessctl", ["-m"], (code, out) => {
        const f = out.split(",")
        if (code === 0 && f.length > 3) pane.brightness = parseInt(f[3]) / 100
    })

    Group {
        Row {
            x: Tokens.settingsGroupPadding; height: 128; spacing: 24
            Repeater {
                model: Qt.application.screens
                Column {
                    required property var modelData
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 120; height: width * parent.modelData.height / Math.max(1, parent.modelData.width)
                        radius: 4; color: Tokens.dark ? "#1D1D1F" : "#2C2C2E"
                        border.width: 3; border.color: Tokens.labelTertiary
                        Image {
                            anchors.fill: parent; anchors.margins: 3
                            source: AssetPaths.wallpaper(ShellSettings.wallpaper, Tokens.dark)
                            sourceSize: Qt.size(240, 150); fillMode: Image.PreserveAspectCrop; asynchronous: true
                        }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: parent.modelData.name; font: Tokens.emphasizedFont; color: Tokens.labelPrimary
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: (parent.modelData.width * parent.modelData.devicePixelRatio) + " × " + (parent.modelData.height * parent.modelData.devicePixelRatio)
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
            }
        }
    }
    Group {
        Repeater {
            model: Qt.application.screens
            SettingRow {
                required property var modelData
                label: qsTr("Resolution (%1)").arg(modelData.name)
                detail: qsTr("Change it in your compositor settings for now.")
                Text {
                    text: qsTr("%1 × %2 at %3×").arg(modelData.width).arg(modelData.height).arg(modelData.devicePixelRatio)
                    font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
            }
        }
        SettingRow {
            label: qsTr("Brightness")
            enabled: pane.canDim
            detail: pane.canDim ? "" : qsTr("No adjustable backlight (brightnessctl not installed).")
            Slider {
                width: 220
                value: pane.brightness
                leftIcon: "sun.min"; rightIcon: "sun.max"
                onMoved: (v) => { pane.brightness = v; SystemInfo.run("brightnessctl", ["set", Math.round(v * 100) + "%"], null) }
            }
        }
    }
    Group {
        SettingRow { label: qsTr("Night Shift…"); enabled: false; PushButton { text: qsTr("Night Shift…"); enabled: false } }
    }
}
