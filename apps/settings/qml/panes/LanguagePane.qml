import QtQuick
import ShelfKit
import ShelfSettings

// General > Language & Region: the session locale (read-only).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property var loc: SystemInfo.locale()

    SectionHeader { text: qsTr("Preferred Languages"); first: true }
    Group {
        SettingRow { label: pane.loc.nativeLanguage || pane.loc.language; detail: qsTr("Primary"); Text { text: pane.loc.name; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
    }
    Group {
        SettingRow { label: qsTr("Region"); Text { text: pane.loc.region; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("First day of week"); Text { text: pane.loc.firstDay; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Time format"); Text { text: pane.loc.timeFormat; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Measurement system"); Text { text: pane.loc.measurement; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Number format"); Text { text: pane.loc.numberExample; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("Currency"); Text { text: pane.loc.currency; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
    }
    Text {
        x: Tokens.settingsGroupPadding; width: parent.width - 2 * x
        text: pane.loc.dateExample
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
    }
}
