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

    Group {
        SettingRow { label: qsTr("Alert sound"); enabled: false; PopupButton { value: qsTr("Tink") } }
        SettingRow { label: qsTr("Play sound on startup"); enabled: false; Switch { checked: false } }
        SettingRow { label: qsTr("Play user interface sound effects"); enabled: false; Switch { checked: true } }
    }
    SectionHeader { text: qsTr("Output & Input") }
    Group {
        SettingRow {
            label: qsTr("Output device")
            enabled: pane.available
            Text { text: pane.device !== "" ? pane.device : (pane.available ? qsTr("Default") : qsTr("Not available")); font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
        SettingRow {
            label: qsTr("Output volume")
            enabled: pane.available
            detail: pane.available ? "" : qsTr("PipeWire (wpctl) isn't answering, so volume can't be changed here.")
            Slider {
                width: 220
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
