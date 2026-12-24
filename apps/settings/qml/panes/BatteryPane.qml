import QtQuick
import ShelfKit
import ShelfSettings

// Battery (laptops only): charge + state from /sys/class/power_supply (also shown under the toolbar title, like
// macOS). Low Power Mode is power-profiles-daemon's power-saver profile and Battery Health the maximum capacity
// (Power backend); usage history and charge limits are dimmed with the reason.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property int level: -1
    property string chargeState: ""
    readonly property string subtitle: level < 0 ? "" : chargeState === "Full" ? qsTr("Fully Charged")
        : chargeState === "Charging" ? qsTr("Charging · %1%").arg(level) : qsTr("%1%").arg(level)
    Component.onCompleted: SystemInfo.run("sh", ["-c", "cat /sys/class/power_supply/BAT*/capacity /sys/class/power_supply/BAT*/status 2>/dev/null"], (code, out) => {
        const f = out.trim().split(/\s+/)
        if (f.length >= 2 && !isNaN(parseInt(f[0]))) { pane.level = parseInt(f[0]); pane.chargeState = f[1] }
    })

    Group {
        visible: !SystemInfo.hasBattery
        SettingRow {
            objectName: "noBattery"
            label: qsTr("No Battery")
            detail: qsTr("This computer has no battery. It runs on the power outlet.")
        }
    }
    Group {
        SettingRow {
            label: qsTr("Low Power Mode")
            enabled: Power.hasPowerProfiles
            detail: Power.hasPowerProfiles ? "" : qsTr("Needs the power-profiles-daemon package.")
            // power-profiles-daemon has no "only on battery" rule, so Shelf offers Never / Always
            PopupButton {
                options: [{ value: false, text: qsTr("Never") }, { value: true, text: qsTr("Always") }]
                value: Power.lowPowerMode
                onActivated: (v) => Power.setLowPowerMode(v)
            }
        }
    }
    Group {
        visible: SystemInfo.hasBattery
        SettingRow {
            label: qsTr("Battery Health")
            detail: Power.maximumCapacity >= 0 ? qsTr("Maximum capacity %1%").arg(Power.maximumCapacity) : ""
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Power.maximumCapacity < 0 ? qsTr("Unknown") : Power.maximumCapacity >= 80 ? qsTr("Normal") : qsTr("Service Recommended")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
        TipRow {
            label: qsTr("Charging")
            reason: qsTr("Charge limits (charge_control_end_threshold) need administrator rights to change.")
            SFSymbol { name: "info.circle"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelSecondary }
        }
    }
    Group {
        visible: SystemInfo.hasBattery
        Column {
            width: parent.width
            padding: Tokens.settingsGroupPadding
            spacing: Tokens.settingsGroupPadding
            Tip {
                reason: qsTr("Shelf doesn't record battery history yet.")
                SegmentedControl {
                    width: pane.width - 2 * Tokens.settingsGroupPadding
                    model: [qsTr("Last 24 Hours"), qsTr("Last 10 Days")]
                }
            }
            Text {
                visible: text !== ""
                text: pane.subtitle
                font: Tokens.bodyFont; color: Tokens.labelPrimary
            }
            Text {
                width: parent.width - 2 * parent.padding
                text: qsTr("Shelf doesn't record battery level and screen usage history yet.")
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                wrapMode: Text.WordWrap
            }
        }
    }
    FooterButtons {
        Tip { reason: qsTr("Shelf has no wake for network access or other battery options yet."); PushButton { text: qsTr("Options…") } }
        Tip { reason: qsTr("Shelf has no help book."); HelpButton {} }
    }
}
