import QtQuick
import ShelfKit
import ShelfSettings

// Sound. Sound Effects are ShellSettings keys the shell's player follows (alert sound and volume, output device, UI
// sounds, volume feedback, startup chime); Output & Input are PipeWire devices through pactl (Audio backend):
// pick the default output/input, set its volume and mute, and watch the live input level while Input is showing.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    property int tab: 0   // 0 Output, 1 Input
    readonly property bool inputTab: tab === 1
    readonly property var devices: inputTab ? Audio.inputs : Audio.outputs
    readonly property var alertOptions: {
        const out = [{ value: "", text: qsTr("Default") }]
        for (const id of ["basso", "blow", "bottle", "frog", "funk", "glass", "hero", "morse", "ping", "pop", "purr", "sosumi", "submarine", "tink"])
            out.push({ value: id, text: id.charAt(0).toUpperCase() + id.slice(1) })
        return out
    }
    readonly property var effectsDeviceOptions: {
        const out = [{ value: "", text: qsTr("Selected Sound Output Device") }]
        for (const d of Audio.outputs)
            out.push({ value: d.name, text: d.description })
        if (ShellSettings.soundEffectsDevice !== "" && !out.some((o) => o.value === ShellSettings.soundEffectsDevice))
            out.push({ value: ShellSettings.soundEffectsDevice, text: qsTr("%1 (not connected)").arg(ShellSettings.soundEffectsDevice) })
        return out
    }
    function deviceType(d) {
        return d.type === "usb" ? qsTr("USB") : d.type === "bluetooth" ? qsTr("Bluetooth")
             : /hdmi|displayport/i.test(d.name) ? qsTr("HDMI") : qsTr("Built-in")
    }

    Component.onCompleted: Audio.refresh()
    // the input meter records only while the Input tab is on screen
    Binding { target: Audio; property: "metering"; value: pane.inputTab && pane.visible }
    Component.onDestruction: Audio.metering = false

    SectionHeader { text: qsTr("Sound Effects"); first: true }
    Group {
        SettingRow {
            label: qsTr("Alert sound")
            PopupButton {
                options: pane.alertOptions
                value: ShellSettings.alertSound
                onActivated: (v) => {
                    ShellSettings.alertSound = v
                    Audio.playAlert(v, ShellSettings.alertVolume, ShellSettings.soundEffectsDevice)   // macOS plays the pick
                }
            }
        }
        SettingRow {
            label: qsTr("Play sound effects through")
            PopupButton {
                options: pane.effectsDeviceOptions
                value: ShellSettings.soundEffectsDevice
                onActivated: (v) => ShellSettings.soundEffectsDevice = v
            }
        }
        SettingRow {
            label: qsTr("Alert volume")
            Slider {
                width: Tokens.settingsSliderWidth
                value: ShellSettings.alertVolume
                ticks: [0, 0.2, 0.4, 0.6, 0.8, 1]
                leftIcon: "speaker.fill"; rightIcon: "speaker.wave.3.fill"
                onMoved: (v) => ShellSettings.alertVolume = v
                onReleased: Audio.playAlert(ShellSettings.alertSound, ShellSettings.alertVolume, ShellSettings.soundEffectsDevice)
            }
        }
        SettingRow {
            label: qsTr("Play sound on startup")
            Switch { checked: ShellSettings.startupSound; onToggled: (v) => ShellSettings.startupSound = v }
        }
        SettingRow {
            label: qsTr("Play user interface sound effects")
            Switch { checked: ShellSettings.uiSounds; onToggled: (v) => ShellSettings.uiSounds = v }
        }
        SettingRow {
            label: qsTr("Play feedback when volume is changed")
            Switch { checked: ShellSettings.volumeFeedback; onToggled: (v) => ShellSettings.volumeFeedback = v }
        }
    }
    SectionHeader { text: qsTr("Output & Input") }
    Group {
        Item {
            width: parent.width; height: Tokens.settingsSegmentHeight + 2 * Tokens.settingsGroupPadding
            SegmentedControl {
                x: Tokens.settingsGroupPadding; y: Tokens.settingsGroupPadding
                width: parent.width - 2 * x
                model: [qsTr("Output"), qsTr("Input")]
                currentIndex: pane.tab
                onActivated: (i) => pane.tab = i
            }
        }
        SettingRow {
            visible: !Audio.available || pane.devices.length === 0
            enabled: false
            label: !Audio.available ? qsTr("PipeWire (pactl) isn't answering, so devices can't be changed here.")
                 : pane.inputTab ? qsTr("No input devices found") : qsTr("No output devices found")
        }
        Repeater {
            model: pane.devices
            SettingRow {
                id: deviceRow
                required property var modelData
                required property int index
                topSeparator: index > 0
                clickable: true
                label: modelData.description
                labelColor: modelData.isDefault ? Tokens.accent : Tokens.labelPrimary
                onClicked: pane.inputTab ? Audio.setDefaultInput(modelData.name) : Audio.setDefaultOutput(modelData.name)
                Text {
                    width: Tokens.settingsDeviceTypeWidth
                    anchors.verticalCenter: parent.verticalCenter
                    text: pane.deviceType(deviceRow.modelData)
                    font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
                SFSymbol {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"; pointSize: Tokens.settingsInfoGlyph
                    color: Tokens.accent
                    opacity: deviceRow.modelData.isDefault ? 1 : 0
                }
            }
        }
    }
    Group {
        visible: !pane.inputTab
        SettingRow {
            label: qsTr("Output volume")
            enabled: Audio.available && Audio.defaultOutput !== ""
            Slider {
                width: Tokens.settingsSliderWidth
                value: Audio.outputVolume
                leftIcon: "speaker.fill"; rightIcon: "speaker.wave.3.fill"
                onMoved: (v) => Audio.setOutputVolume(v)
            }
        }
        SettingRow {
            label: qsTr("Mute")
            enabled: Audio.available && Audio.defaultOutput !== ""
            Switch { checked: Audio.outputMuted; onToggled: (on) => Audio.setOutputMuted(on) }
        }
    }
    Group {
        visible: pane.inputTab
        SettingRow {
            label: qsTr("Input volume")
            enabled: Audio.available && Audio.defaultInput !== ""
            Slider {
                width: Tokens.settingsSliderWidth
                value: Audio.inputVolume
                leftIcon: "mic"; rightIcon: "mic.fill"
                onMoved: (v) => Audio.setInputVolume(v)
            }
        }
        SettingRow {
            label: qsTr("Input level")
            enabled: Audio.available && Audio.defaultInput !== ""
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: Tokens.settingsLevelSegmentGap
                Repeater {
                    model: Tokens.settingsLevelSegments
                    Rectangle {
                        required property int index
                        width: Tokens.settingsLevelSegmentWidth; height: Tokens.settingsLevelSegmentHeight
                        radius: Tokens.settingsLevelSegmentRadius
                        color: Audio.inputLevel * Tokens.settingsLevelSegments > index ? Tokens.accent : Tokens.settingsControl
                    }
                }
            }
        }
    }
}
