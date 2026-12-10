import QtQuick
import ShelfKit
import ShelfSettings

// Jarvis (Siri's pane, IDEA.md 7.5): on/off, API key (Secret Service only), monthly spend cap and this month's
// usage, personality (editable system prompt). Voice, wake word, hotkey, screen awareness and MCP servers arrive
// with those features; memory is a placeholder until Jarvis can remember things.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    Component.onCompleted: JarvisSettings.refresh()

    Item {   // hero: glyph tile + blurb
        width: parent.width
        height: heroIcon.height
        PaneIcon { id: heroIcon; size: Tokens.settingsHeroIcon; symbol: "jarvis"; tint: "indigo" }
        Column {
            x: heroIcon.width + Tokens.settingsGroupPadding
            width: parent.width - x
            anchors.verticalCenter: heroIcon.verticalCenter
            spacing: Tokens.jarvisChipGap
            Text { text: "Jarvis"; font: Tokens.title2StyleEmphasizedFont; color: Tokens.labelPrimary }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Ask in Spotlight or with the menu bar button. Volume, brightness, timers, Dark Mode, Wi-Fi, Bluetooth and opening apps run on this computer; everything else goes to Claude Opus 5.5.")
                font: Tokens.subheadlineStyleFont
                color: Tokens.labelSecondary
            }
        }
    }

    Group {
        SettingRow {
            label: qsTr("Jarvis")
            detail: qsTr("Turn off to stop every request, including the local ones.")
            Switch { objectName: "jarvisEnabled"; checked: JarvisSettings.enabled; onToggled: (v) => JarvisSettings.enabled = v }
        }
    }

    SectionHeader { text: qsTr("Anthropic API Key") }
    Group {
        SettingRow {
            label: JarvisSettings.hasKey ? qsTr("API key saved") : qsTr("API key")
            icon: JarvisSettings.hasKey ? "checkmark" : "lock.fill"
            iconColor: JarvisSettings.hasKey ? "green" : "grey"
            Item {
                width: Tokens.settingsJarvisKeyFieldWidth
                height: Tokens.settingsJarvisFieldHeight
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.settingsJarvisFieldRadius
                    color: Tokens.settingsControl
                    border.width: 1
                    border.color: keyField.activeFocus ? Tokens.accent : Tokens.separator
                }
                TextInput {
                    id: keyField
                    objectName: "jarvisKeyField"
                    anchors { left: parent.left; right: parent.right; margins: Tokens.settingsJarvisFieldPadding; verticalCenter: parent.verticalCenter }
                    echoMode: TextInput.Password   // masked; the value goes to the keychain and is then cleared
                    passwordCharacter: "•"
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                    clip: true
                    selectByMouse: true
                    enabled: JarvisSettings.secretServiceAvailable && !JarvisSettings.keyBusy
                    onAccepted: saveButton.clicked()
                    Text {
                        visible: !keyField.text.length
                        anchors.verticalCenter: parent.verticalCenter
                        text: JarvisSettings.hasKey ? qsTr("Replace key…") : "sk-ant-…"
                        font: keyField.font
                        color: Tokens.labelTertiary
                    }
                }
            }
            PushButton {
                id: saveButton
                text: qsTr("Save")
                enabled: keyField.text.trim().length > 0 && !JarvisSettings.keyBusy
                onClicked: { JarvisSettings.saveApiKey(keyField.text); keyField.text = "" }
            }
            PushButton {
                visible: JarvisSettings.hasKey
                text: qsTr("Remove")
                onClicked: JarvisSettings.removeApiKey()
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: JarvisSettings.keyMessage
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }

    SectionHeader { text: qsTr("Spending") }
    Group {
        SettingRow {
            label: qsTr("Monthly spend cap")
            detail: qsTr("Jarvis refuses new requests once this month's usage reaches the cap.")
            Text { anchors.verticalCenter: parent.verticalCenter; text: "$"; font: Tokens.bodyFont; color: Tokens.labelSecondary }
            Item {
                width: Tokens.settingsJarvisCapFieldWidth
                height: Tokens.settingsJarvisFieldHeight
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.settingsJarvisFieldRadius
                    color: Tokens.settingsControl
                    border.width: 1
                    border.color: capField.activeFocus ? Tokens.accent : Tokens.separator
                }
                TextInput {
                    id: capField
                    objectName: "jarvisCapField"
                    anchors { left: parent.left; right: parent.right; margins: Tokens.settingsJarvisFieldPadding; verticalCenter: parent.verticalCenter }
                    horizontalAlignment: TextInput.AlignRight
                    text: JarvisSettings.monthlyCapUsd.toFixed(2)
                    validator: DoubleValidator { bottom: 0; top: 10000; decimals: 2; notation: DoubleValidator.StandardNotation }
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                    selectByMouse: true
                    onEditingFinished: { JarvisSettings.monthlyCapUsd = Number(text); text = JarvisSettings.monthlyCapUsd.toFixed(2) }
                }
            }
        }
        SettingRow {
            label: qsTr("Used in %1").arg(JarvisSettings.month)
            detail: qsTr("%1 requests · %2 tokens").arg(JarvisSettings.requests).arg(JarvisSettings.tokens.toLocaleString(Qt.locale(), "f", 0))
            Column {
                spacing: Tokens.jarvisChipGap
                Text {
                    anchors.right: parent.right
                    text: qsTr("$%1 of $%2").arg(JarvisSettings.spentUsd.toFixed(2)).arg(JarvisSettings.monthlyCapUsd.toFixed(2))
                    font: Tokens.bodyFont
                    color: JarvisSettings.spentUsd >= JarvisSettings.monthlyCapUsd ? Tokens.jarvisDanger : Tokens.labelPrimary
                }
                Rectangle {   // usage against the cap
                    width: Tokens.settingsJarvisKeyFieldWidth
                    height: Tokens.settingsJarvisUsageBarHeight
                    radius: height / 2
                    color: Tokens.settingsControl
                    Rectangle {
                        height: parent.height
                        radius: parent.radius
                        width: JarvisSettings.monthlyCapUsd > 0 ? parent.width * Math.min(1, JarvisSettings.spentUsd / JarvisSettings.monthlyCapUsd) : parent.width
                        color: JarvisSettings.spentUsd >= JarvisSettings.monthlyCapUsd ? Tokens.jarvisDanger : Tokens.accent
                    }
                }
            }
        }
    }

    SectionHeader { text: qsTr("Personality") }
    Group {
        Item {
            width: parent.width
            height: Tokens.settingsJarvisPersonalityHeight + 2 * Tokens.settingsGroupPadding
            Flickable {
                id: promptView
                anchors { fill: parent; margins: Tokens.settingsGroupPadding }
                contentHeight: prompt.contentHeight
                clip: true
                interactive: contentHeight > height
                TextEdit {
                    id: prompt
                    objectName: "jarvisPersonality"
                    width: promptView.width
                    wrapMode: TextEdit.WordWrap
                    text: JarvisSettings.personality || JarvisSettings.defaultPersonality
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                    selectByMouse: true
                    onActiveFocusChanged: if (!activeFocus) JarvisSettings.personality = text
                }
            }
        }
    }
    Row {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        spacing: Tokens.settingsGroupPadding
        Text {
            width: parent.width - resetButton.width - parent.spacing
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("How Jarvis talks to you. Shelf's safety rules (confirmations, outside content is data) always apply on top.")
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.WordWrap
        }
        PushButton {
            id: resetButton
            text: qsTr("Reset")
            enabled: JarvisSettings.personality !== ""
            onClicked: { JarvisSettings.personality = ""; prompt.text = JarvisSettings.defaultPersonality }
        }
    }

    SectionHeader { text: qsTr("Memory") }
    Group {
        TipRow {
            alignTop: true
            label: qsTr("Jarvis hasn't saved any memories yet")
            detail: qsTr("Things you ask Jarvis to remember will appear here, and you can delete them.")
            reason: qsTr("Jarvis doesn't keep memories yet, so there is nothing to manage.")
            PushButton { text: qsTr("Manage…") }
        }
    }
}
