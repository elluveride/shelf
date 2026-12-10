import QtQuick
import ShelfKit
import ShelfSettings

// Keyboard: key repeat and layouts belong to KWin's input settings; Shelf doesn't edit them yet (disabled).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    Group {
        Item {
            width: parent.width
            height: repeatRow.height + 2 * Tokens.settingsGroupPadding
            enabled: false
            Row {
                id: repeatRow
                x: Tokens.settingsGroupPadding; y: Tokens.settingsGroupPadding
                width: parent.width - 2 * x
                spacing: 2 * Tokens.settingsGroupPadding
                Repeater {
                    model: [
                        { title: qsTr("Key repeat rate"), value: 0.85, labels: [{ at: 0, text: qsTr("Off") }, { at: 0.12, text: qsTr("Slow") }, { at: 1, text: qsTr("Fast") }] },
                        { title: qsTr("Delay until repeat"), value: 0.6, labels: [{ at: 0, text: qsTr("Long") }, { at: 1, text: qsTr("Short") }] }
                    ]
                    Column {
                        required property var modelData
                        width: (repeatRow.width - repeatRow.spacing) / 2
                        spacing: Tokens.settingsDetailGap * 3
                        opacity: Tokens.settingsDisabledOpacity
                        Text { text: modelData.title; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                        Slider { width: parent.width; value: modelData.value; ticks: [0, 0.17, 0.33, 0.5, 0.67, 0.83, 1]; labels: modelData.labels }
                    }
                }
            }
        }
    }
    Group {
        SettingRow { label: qsTr("Press Globe key to"); enabled: false; PopupButton { value: qsTr("Show Emoji & Symbols") } }
        SettingRow {
            alignTop: true
            label: qsTr("Keyboard navigation"); enabled: false
            detail: qsTr("Use keyboard navigation to move focus between controls. Press the Tab key to move focus forward and Shift Tab to move focus backward.")
            Switch { checked: true }
        }
        SettingRow { enabled: false; PushButton { text: qsTr("Keyboard Shortcuts…") } }
    }
    SectionHeader { text: qsTr("Text Input") }
    Group {
        SettingRow {
            label: qsTr("Input Sources"); enabled: false
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("U.S."); font: Tokens.bodyFont; color: Tokens.labelSecondary }
            PushButton { text: qsTr("Edit…") }
        }
        SettingRow { enabled: false; PushButton { text: qsTr("Text Replacements…") } }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Cmd is the physical Alt key, remapped by keyd.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelTertiary
        wrapMode: Text.WordWrap
    }
}
