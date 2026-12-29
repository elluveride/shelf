import QtQuick
import ShelfKit
import ShelfSettings

// Displays > Night Shift…: KWin's Night Light (NightShift backend). Schedule Off / Custom / Sunset to Sunrise (KDE's
// location-based times) / Always On (Shelf: Night Light's constant mode); colour temperature with a live preview
// while dragging.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    readonly property var times: {
        const out = []
        for (let h = 0; h < 24; ++h)
            for (const m of [0, 30])
                out.push({ value: (h < 10 ? "0" : "") + h + ":" + (m ? "30" : "00"),
                           text: Qt.formatTime(new Date(2000, 0, 1, h, m), Qt.locale().timeFormat(Locale.ShortFormat)) })
        for (const t of [NightShift.from, NightShift.to])   // a time set in KDE's own settings still shows
            if (!out.some((o) => o.value === t)) out.push({ value: t, text: t })
        return out
    }
    // slider: 0 = Less Warm (coolest) .. 1 = More Warm (warmest)
    function kelvinAt(v) { return Math.round(NightShift.coolest - v * (NightShift.coolest - NightShift.warmest)) }
    Component.onCompleted: NightShift.refresh()

    Group {
        SettingRow {
            alignTop: true
            label: qsTr("Night Shift")
            detail: qsTr("Night Shift automatically shifts the colors of your display to the warmer end of the color spectrum after dark. This may help you get a better night's sleep.")
        }
    }
    Group {
        SettingRow {
            label: qsTr("Schedule")
            enabled: NightShift.available
            detail: NightShift.available ? "" : qsTr("These displays can't change color temperature.")
            PopupButton {
                options: [{ value: "off", text: qsTr("Off") }, { value: "custom", text: qsTr("Custom") },
                          { value: "sunset", text: qsTr("Sunset to Sunrise") }, { value: "always", text: qsTr("Always On") }]
                value: NightShift.schedule
                onActivated: (v) => NightShift.setSchedule(v)
            }
        }
        SettingRow {
            visible: NightShift.schedule === "custom"
            indent: 1
            label: qsTr("From")
            PopupButton { options: pane.times; value: NightShift.from; onActivated: (v) => NightShift.setFrom(v) }
        }
        SettingRow {
            visible: NightShift.schedule === "custom"
            indent: 1
            label: qsTr("To")
            PopupButton { options: pane.times; value: NightShift.to; onActivated: (v) => NightShift.setTo(v) }
        }
        SettingRow {
            label: qsTr("Turn on until tomorrow")
            enabled: NightShift.available && (NightShift.untilTomorrow || NightShift.schedule !== "always")
            detail: enabled ? qsTr("Until %1. Then the schedule counts again.").arg(NightShift.until.toLocaleString(Qt.locale(), "dddd ") + NightShift.until.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)) : ""
            Switch { checked: NightShift.untilTomorrow; onToggled: (v) => NightShift.setUntilTomorrow(v) }
        }
        SettingRow {
            label: qsTr("Color temperature")
            enabled: NightShift.available
            Slider {
                id: warmth
                // while dragging: KWin previews the temperature; the setting is written once, on release
                property int dragK: -1
                width: Tokens.settingsSliderWidth
                value: (NightShift.coolest - (dragK > 0 ? dragK : NightShift.temperature)) / (NightShift.coolest - NightShift.warmest)
                labels: [{ at: 0, text: qsTr("Less Warm") }, { at: 1, text: qsTr("More Warm") }]
                onMoved: (v) => {
                    if (!pressed) { NightShift.setTemperature(pane.kelvinAt(v)); return }   // arrow keys
                    dragK = pane.kelvinAt(v)
                    NightShift.preview(dragK)
                }
                onReleased: {
                    if (dragK > 0) NightShift.setTemperature(dragK)
                    NightShift.stopPreview()
                    dragK = -1
                }
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        visible: NightShift.live
        text: NightShift.running ? qsTr("Night Shift is on now.") : qsTr("Night Shift is off now.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
