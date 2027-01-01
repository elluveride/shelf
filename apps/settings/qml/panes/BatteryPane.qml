import QtQuick
import ShelfKit
import ShelfSettings

// Battery (laptops only): charge + state from /sys/class/power_supply (also shown under the toolbar title, like
// macOS). Low Power Mode is power-profiles-daemon's power-saver profile and Battery Health the maximum capacity
// (Power backend), the history is UPower's (BatteryHistory); charge limits are dimmed with the reason.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    property int level: -1
    property int span: 0   // 0: 24 hours, 1: 10 days
    Timer { interval: 120000; repeat: true; running: SystemInfo.hasBattery; onTriggered: BatteryHistory.refresh() }
    property string chargeState: ""
    readonly property string subtitle: level < 0 ? "" : chargeState === "Full" ? qsTr("Fully Charged")
        : chargeState === "Charging" ? qsTr("Charging · %1%").arg(level) : qsTr("%1%").arg(level)
    Component.onCompleted: { const c = SystemInfo.charge(); level = c.level; chargeState = c.state }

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
            reason: qsTr("Only an administrator can set a charge limit, and Shelf can\u2019t ask for that yet.")
            SFSymbol { name: "info.circle"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelSecondary }
        }
    }
    Group {
        visible: SystemInfo.hasBattery
        Column {
            width: parent.width
            padding: Tokens.settingsGroupPadding
            spacing: Tokens.settingsGroupPadding
            SegmentedControl {
                objectName: "historySpan"
                width: pane.width - 2 * Tokens.settingsGroupPadding
                model: [qsTr("Last 24 Hours"), qsTr("Last 10 Days")]
                currentIndex: pane.span
                onActivated: (i) => pane.span = i
            }
            Text {
                visible: text !== ""
                text: pane.subtitle
                font: Tokens.bodyFont; color: Tokens.labelPrimary
            }
            Text {
                text: pane.span === 0 ? qsTr("Battery Level") : qsTr("Battery Usage")
                font: Tokens.headlineStyleFont; color: Tokens.labelPrimary
            }
            BatteryChart {
                visible: BatteryHistory.known
                width: parent.width - 2 * parent.padding
                daily: pane.span === 1
            }
            Text {
                width: parent.width - 2 * parent.padding
                text: !BatteryHistory.known ? (BatteryHistory.asked ? qsTr("Nothing has been recorded yet. UPower (upower.service) records the battery while it runs.") : "")
                    : pane.span === 0 ? qsTr("Where nothing is drawn, nothing was recorded. The line below marks when it was charging.")
                                      : qsTr("How much of a full battery each day used. Days without a bar have no record.")
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                wrapMode: Text.WordWrap
            }
        }
    }
    FooterButtons {
        Tip { reason: qsTr("Shelf has no more battery options."); PushButton { text: qsTr("Options…") } }
        Tip { reason: qsTr("Shelf has no help book."); HelpButton {} }
    }
}
