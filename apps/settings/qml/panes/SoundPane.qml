import QtQuick
import ShelfKit
import ShelfSettings

// Sound: output volume and mute through PipeWire's wpctl when it answers; otherwise the controls are disabled.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property bool available: false
    property real volume: 0
    property bool muted: false
    property string device: ""
    function refresh() {
        if (!SystemInfo.hasProgram("wpctl")) return
        SystemInfo.run("wpctl", ["get-volume", "@DEFAULT_AUDIO_SINK@"], (code, out) => {
            const m = /Volume:\s*([\d.]+)/.exec(out)
            pane.available = code === 0 && !!m
            if (m) { pane.volume = Math.min(1, parseFloat(m[1])); pane.muted = out.indexOf("MUTED") >= 0 }
        })
        SystemInfo.run("wpctl", ["inspect", "@DEFAULT_AUDIO_SINK@"], (code, out) => {
            const m = /node\.description = "([^"]*)"/.exec(out)
            if (m) pane.device = m[1]
        })
    }
    Component.onCompleted: refresh()

    SectionHeader { text: qsTr("Sound Effects"); first: true }
    Group {
        SettingRow { label: qsTr("Alert sound"); enabled: false; PopupButton { value: qsTr("Tink") } }
        SettingRow { label: qsTr("Play sound effects through"); enabled: false; PopupButton { value: qsTr("Selected Sound Output Device") } }
        SettingRow {
            label: qsTr("Alert volume"); enabled: false
            Slider { width: Tokens.settingsSliderWidth; value: 1; ticks: [0, 0.2, 0.4, 0.6, 0.8, 1]; leftIcon: "speaker.fill"; rightIcon: "speaker.wave.3.fill" }
        }
        SettingRow { label: qsTr("Play sound on startup"); enabled: false; Switch { checked: false } }
        SettingRow { label: qsTr("Play user interface sound effects"); enabled: false; Switch { checked: true } }
        SettingRow { label: qsTr("Play feedback when volume is changed"); enabled: false; Switch { checked: false } }
    }
    SectionHeader { text: qsTr("Output & Input") }
    Group {
        Item {
            width: parent.width; height: Tokens.settingsSegmentHeight + 2 * Tokens.settingsGroupPadding
            SegmentedControl {
                x: Tokens.settingsGroupPadding; y: Tokens.settingsGroupPadding
                width: parent.width - 2 * x
                model: [qsTr("Output"), qsTr("Input")]
                currentIndex: 0
                // only the output side is wired (wpctl default sink); Input stays unselectable
            }
        }
        SettingRow {
            label: pane.device !== "" ? pane.device : (pane.available ? qsTr("Default") : qsTr("No output device"))
            enabled: pane.available
            Text { text: qsTr("Default"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Output volume")
            enabled: pane.available
            detail: pane.available ? "" : qsTr("PipeWire (wpctl) isn't answering, so volume can't be changed here.")
            Slider {
                width: Tokens.settingsSliderWidth
                value: pane.volume
                leftIcon: "speaker.fill"; rightIcon: "speaker.wave.3.fill"
                onMoved: (v) => { pane.volume = v; SystemInfo.run("wpctl", ["set-volume", "@DEFAULT_AUDIO_SINK@", v.toFixed(2)], null) }
            }
        }
        SettingRow {
            label: qsTr("Mute")
            enabled: pane.available
            Switch {
                checked: pane.muted
                onToggled: (on) => { pane.muted = on; SystemInfo.run("wpctl", ["set-mute", "@DEFAULT_AUDIO_SINK@", on ? "1" : "0"], null) }
            }
        }
    }
}
