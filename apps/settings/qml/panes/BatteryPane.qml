import QtQuick
import ShelfKit
import ShelfSettings

// Battery (laptops only): charge + state from /sys/class/power_supply (also shown under the toolbar title, like
// macOS); power settings and usage history are disabled until Shelf manages/records them.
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
        SettingRow { label: qsTr("Low Power Mode"); enabled: false; PopupButton { value: qsTr("Never") } }
    }
    Group {
        SettingRow {
            label: qsTr("Battery Health"); enabled: false
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Normal"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "info.circle"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelSecondary }
        }
        SettingRow {
            label: qsTr("Charging"); enabled: false
            SFSymbol { name: "info.circle"; pointSize: Tokens.settingsInfoGlyph; color: Tokens.labelSecondary }
        }
    }
    Group {
        Column {
            width: parent.width
            padding: Tokens.settingsGroupPadding
            spacing: Tokens.settingsGroupPadding
            SegmentedControl {
                width: parent.width - 2 * parent.padding
                enabled: false
                model: [qsTr("Last 24 Hours"), qsTr("Last 10 Days")]
            }
            Text {
                text: pane.subtitle !== "" ? pane.subtitle : qsTr("No battery found")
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
        PushButton { text: qsTr("Options…"); enabled: false }
        HelpButton { enabled: false }
    }
}
