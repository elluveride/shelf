import QtQuick
import ShelfKit
import ShelfSettings

// Keyboard: key repeat rate and delay are KWin's (kcminputrc [Keyboard], applied live); input sources are
// kxkbrc's layouts, and Keyboard Shortcuts… lists the global shortcuts in kglobalshortcutsrc (KeyboardSettings backend).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    InputSourcesSheet { id: sources }
    TextReplacementsSheet { id: replacements }

    // slider position <-> stop index (7 evenly spaced ticks, like macOS)
    readonly property var ticks: [0, 1 / 6, 2 / 6, 3 / 6, 4 / 6, 5 / 6, 1]
    function stopAt(v) { return Math.round(v * 6) }

    Group {
        Item {
            width: parent.width
            height: repeatRow.height + 2 * Tokens.settingsGroupPadding
            Row {
                id: repeatRow
                x: Tokens.settingsGroupPadding; y: Tokens.settingsGroupPadding
                width: parent.width - 2 * x
                spacing: 2 * Tokens.settingsGroupPadding
                Column {
                    width: (repeatRow.width - repeatRow.spacing) / 2
                    spacing: Tokens.settingsDetailGap * 3
                    Text { text: qsTr("Key repeat rate"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    Slider {
                        width: parent.width
                        value: KeyboardSettings.rateIndex / 6
                        steps: 6
                        ticks: pane.ticks
                        labels: [{ at: 0, text: qsTr("Off") }, { at: 1 / 6, text: qsTr("Slow") }, { at: 1, text: qsTr("Fast") }]
                        onMoved: (v) => KeyboardSettings.setRateIndex(pane.stopAt(v))
                    }
                }
                Column {
                    width: (repeatRow.width - repeatRow.spacing) / 2
                    spacing: Tokens.settingsDetailGap * 3
                    Text { text: qsTr("Delay until repeat"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    Slider {
                        width: parent.width
                        enabled: KeyboardSettings.repeatEnabled
                        value: KeyboardSettings.delayIndex / 6
                        steps: 6
                        ticks: pane.ticks
                        labels: [{ at: 0, text: qsTr("Long") }, { at: 1, text: qsTr("Short") }]
                        onMoved: (v) => KeyboardSettings.setDelayIndex(pane.stopAt(v))
                    }
                }
            }
        }
    }
    Group {
        TipRow {
            label: qsTr("Press Globe key to")
            reason: qsTr("PC keyboards have no Globe (fn) key that reaches the desktop. Control-Command-Space shows Emoji & Symbols.")
            PopupButton { value: qsTr("Show Emoji & Symbols") }
        }
        SettingRow {
            label: qsTr("Keyboard navigation")
            detail: qsTr("Use keyboard navigation to move focus between controls. Press the Tab key to move focus forward and Shift Tab to move focus backward. When off, Tab only goes to text fields and lists in Shelf\u2019s apps.")
            Switch { objectName: "keyboardNavigation"; checked: TextBehavior.keyboardNavigation; onToggled: (on) => TextBehavior.keyboardNavigation = on }
        }
        SettingRow {
            PushButton { text: qsTr("Keyboard Shortcuts…"); onClicked: pane.navigate("keyboard/shortcuts") }
        }
    }
    SectionHeader { text: qsTr("Text Input") }
    Group {
        SettingRow {
            label: qsTr("Input Sources")
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: KeyboardSettings.inputSourcesText
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
            PushButton { objectName: "editSources"; text: qsTr("Edit…"); onClicked: sources.open = true }
        }
        // Shelf's own apps; ShelfKit's TextBehavior writes ~/.config/shelf/textinput.conf, which every open app watches
        SettingRow {
            label: qsTr("Check spelling while typing")
            detail: TextBehavior.spellingLanguage ? qsTr("Dictionary: %1").arg(TextBehavior.spellingLanguage)
                                                  : qsTr("No dictionary for your language is installed.")
            enabled: TextBehavior.spellingLanguage !== ""
            Switch { objectName: "typingSpelling"; Accessible.name: qsTr("Check spelling while typing"); checked: TextBehavior.spelling; onToggled: (on) => TextBehavior.spelling = on }
        }
        SettingRow {
            label: qsTr("Capitalize words automatically")
            detail: qsTr("In TextEdit, at the start of a sentence.")
            Switch { objectName: "typingCapitals"; Accessible.name: qsTr("Capitalize words automatically"); checked: TextBehavior.capitals; onToggled: (on) => TextBehavior.capitals = on }
        }
        SettingRow {
            label: qsTr("Use smart quotes and dashes")
            detail: qsTr("In TextEdit, but never in code.")
            Switch { objectName: "typingSmartQuotes"; Accessible.name: qsTr("Use smart quotes and dashes"); checked: TextBehavior.smartQuotes; onToggled: (on) => TextBehavior.smartQuotes = on }
        }
        SettingRow {
            label: qsTr("Hold a key to choose an accent")
            detail: qsTr("When off, a held letter repeats.")
            Switch { objectName: "typingAccents"; Accessible.name: qsTr("Hold a key to choose an accent"); checked: TextBehavior.accents; onToggled: (on) => TextBehavior.accents = on }
        }
        SettingRow {
            PushButton { objectName: "textReplacements"; text: qsTr("Text Replacements…"); onClicked: replacements.open = true }
        }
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
