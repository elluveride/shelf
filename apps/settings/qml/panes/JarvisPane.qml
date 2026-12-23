import QtQuick
import ShelfKit
import ShelfSettings

// Jarvis (Siri's pane, IDEA.md 7.5): on/off, API key (Secret Service only), monthly spend cap and this month's
// usage, voice (push-to-talk and what it needs), personality (editable system prompt), memory (every saved fact,
// deletable), conversation retention, and MCP servers (consequential unless marked read-only).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    signal mcpAdded()        // clears the Add Server sheet's fields
    signal focusMcpName()
    property var mcpFields: ({})
    readonly property bool mcpFilled: !!(mcpFields.name || "").trim() && !!(mcpFields.target || "").trim()
    property string mcpError: ""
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

    // Claude account (default without an API key): Jarvis runs on the owner's Claude plan through the official Claude
    // Code CLI. This pane only shows `claude auth status` and opens Terminal on `claude auth login`; the browser
    // sign-in is the user's, and the credentials stay with Claude Code.
    SectionHeader { text: qsTr("Claude Account") }
    Group {
        SettingRow {
            id: accountRow
            objectName: "jarvisClaudeRow"
            readonly property string st: JarvisSettings.claudeState
            label: st === "signedIn" ? (JarvisSettings.claudeEmail ? qsTr("Signed in as %1").arg(JarvisSettings.claudeEmail) : qsTr("Signed in to Claude"))
                 : st === "notInstalled" ? qsTr("Claude Code isn't installed")
                 : st === "checking" ? qsTr("Checking…")
                 : st === "error" ? qsTr("Claude Code isn't responding")
                 : JarvisSettings.signingIn ? qsTr("Finish signing in in your browser…") : qsTr("Not signed in")
            detail: st === "signedIn" ? (JarvisSettings.claudePlan ? qsTr("Claude %1 · Jarvis uses your plan's usage limits").arg(JarvisSettings.claudePlan)
                                                                : qsTr("Jarvis uses your plan's usage limits"))
                  : st === "notInstalled" ? qsTr("Jarvis signs in through Claude Code, Anthropic's official app.")
                  : st === "error" ? JarvisSettings.claudeMessage
                  : JarvisSettings.signingIn ? qsTr("Terminal opened Claude's sign-in. When the browser says you're done, this updates.")
                  : qsTr("Sign in with your Claude Pro or Max account. No API key or bill.")
            icon: st === "signedIn" ? "checkmark" : st === "notInstalled" ? "arrow.down.circle" : "person.crop.circle.fill"
            iconColor: st === "signedIn" ? "green" : st === "notInstalled" ? "orange" : "indigo"
            PushButton {
                objectName: "jarvisSignIn"
                visible: accountRow.st === "signedOut" || accountRow.st === "error"
                text: JarvisSettings.signingIn ? qsTr("Waiting…") : qsTr("Sign In…")
                enabled: !JarvisSettings.signingIn
                onClicked: JarvisSettings.signIn()
            }
            PushButton {
                objectName: "jarvisSignOut"
                visible: accountRow.st === "signedIn"
                text: qsTr("Sign Out")
                onClicked: JarvisSettings.signOut()
            }
            PushButton {
                objectName: "jarvisCheckAgain"
                visible: accountRow.st === "notInstalled"
                text: qsTr("Check Again")
                onClicked: JarvisSettings.checkClaude()
            }
        }
        SettingRow {   // how to install the CLI (never installed for the user)
            id: installRow
            visible: JarvisSettings.claudeState === "notInstalled"
            label: qsTr("Install Claude Code")
            detail: qsTr("Paste this into Terminal, or install the AUR package “%1”. Then choose Check Again.").arg(JarvisSettings.aurPackage)
        }
        Item {   // the command, full width under its row (no separator: part of the row above)
            visible: installRow.visible
            width: parent.width
            height: Tokens.settingsJarvisFieldHeight + Tokens.settingsGroupPadding
            Item {
                id: commandBox
                x: Tokens.settingsGroupPadding
                width: parent.width - 3 * Tokens.settingsGroupPadding - copyButton.width
                height: Tokens.settingsJarvisFieldHeight
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.settingsJarvisFieldRadius
                    color: Tokens.settingsControl
                    border.width: 1
                    border.color: Tokens.separator
                }
                TextInput {   // selectable, read-only
                    id: installField
                    objectName: "jarvisInstallCommand"
                    anchors { left: parent.left; right: parent.right; margins: Tokens.settingsJarvisFieldPadding; verticalCenter: parent.verticalCenter }
                    text: JarvisSettings.installCommand
                    readOnly: true
                    selectByMouse: true
                    clip: true
                    font.family: Tokens.fontFamilyMono
                    font.pixelSize: Tokens.subheadlineStyleFont.pixelSize
                    color: Tokens.labelPrimary
                }
            }
            PushButton {
                id: copyButton
                property bool copied: false
                anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: commandBox.verticalCenter }
                text: copied ? qsTr("Copied") : qsTr("Copy")
                onClicked: { installField.selectAll(); installField.copy(); installField.deselect(); copied = true }
            }
        }
        SettingRow {
            label: qsTr("Use an API key instead")
            detail: qsTr("Pay per request with your own Anthropic API key and a monthly spend cap.")
            Switch {
                objectName: "jarvisUseApiKey"
                checked: JarvisSettings.authMode === "apiKey" || (JarvisSettings.authMode === "auto" && !JarvisSettings.usingClaude)
                onToggled: (v) => JarvisSettings.authMode = v ? "apiKey" : "claude"
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        visible: JarvisSettings.usingClaude
        text: qsTr("Jarvis runs on your Claude plan through Claude Code and shares its usage limits with Claude and Claude Code. Your sign-in stays with Claude Code; Shelf never sees it.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }

    Column {   // the API key (only when Jarvis uses one)
        width: parent.width
        spacing: Tokens.settingsGroupGap
        visible: !JarvisSettings.usingClaude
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
    }

    Group {   // which Claude model answers (agent.json claudeModel / model, per mode)
        SettingRow {
            label: qsTr("Model")
            detail: JarvisSettings.usingClaude
                    ? qsTr("Default lets your Claude plan pick, like Claude Code does. Bigger models use your limits faster.")
                    : qsTr("Opus 5.5 is Jarvis' default. Sonnet and Haiku cost less per request; Fable costs more.")
            PopupButton {
                objectName: "jarvisModel"
                options: JarvisSettings.modelOptions
                value: JarvisSettings.model
                onActivated: (v) => JarvisSettings.model = v
            }
        }
    }

    SectionHeader { text: JarvisSettings.usingClaude ? qsTr("Usage") : qsTr("Spending") }
    Group {
        SettingRow {
            visible: !JarvisSettings.usingClaude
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
            Text {   // Claude account: no dollars, the plan covers it
                objectName: "jarvisIncluded"
                visible: JarvisSettings.usingClaude
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Included with your Claude plan")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
            Column {
                visible: !JarvisSettings.usingClaude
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

    SectionHeader { text: qsTr("Voice") }
    Group {
        SettingRow {
            label: qsTr("Talk to Jarvis")
            detail: qsTr("Hold ⌥Space and speak, release to send. A quick tap keeps listening until you tap again.")
            status: !JarvisSettings.daemonRunning ? qsTr("Jarvis isn't running")
                    : JarvisSettings.voiceStatus.available ? qsTr("Ready (%1)").arg(JarvisSettings.voiceStatus.stt) : qsTr("Not set up")
            statusColor: JarvisSettings.voiceStatus.available ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
        }
        SettingRow {
            visible: JarvisSettings.daemonRunning && !JarvisSettings.voiceStatus.available
            label: qsTr("Speech recognition")
            detail: JarvisSettings.voiceStatus.hint || ""
            icon: "mic"
            iconColor: "orange"
        }
        SettingRow {
            label: qsTr("Speak answers")
            detail: JarvisSettings.voiceStatus.speaks ? qsTr("Answers to spoken questions are read aloud, sentence by sentence (%1).").arg(JarvisSettings.voiceStatus.tts)
                    : (JarvisSettings.voiceStatus.ttsHint || qsTr("Answers to spoken questions are read aloud when Piper is installed."))
            Switch { objectName: "jarvisSpeak"; checked: JarvisSettings.speakAnswers; onToggled: (v) => JarvisSettings.speakAnswers = v }
        }
        SettingRow {
            label: qsTr("Write with Jarvis")
            detail: qsTr("Select text in any app and press ⌥⌘J, or choose Edit > Write with Jarvis…, to rewrite, proofread or summarize it.")
        }
    }

    SectionHeader { text: qsTr("Memory") }
    Group {
        SettingRow {
            label: qsTr("Remember things I ask Jarvis to")
            detail: qsTr("Say “remember that …” and Jarvis saves it here, on this computer. Saved memories go with every request.")
            Switch { objectName: "jarvisMemory"; checked: JarvisSettings.memoryEnabled; onToggled: (v) => JarvisSettings.memoryEnabled = v }
        }
        SettingRow {
            visible: JarvisSettings.memories.length === 0
            label: qsTr("Jarvis hasn't saved any memories yet")
            icon: "note.text"
        }
        Repeater {
            model: JarvisSettings.memories
            SettingRow {
                required property var modelData
                required property int index
                label: modelData.text
                detail: Qt.formatDate(new Date(modelData.created * 1000), "MMM d, yyyy")
                icon: "note.text"
                iconColor: "yellow"
                PushButton { objectName: "memoryDelete" + index; text: qsTr("Delete"); onClicked: JarvisSettings.deleteMemory(modelData.id) }
            }
        }
        SettingRow {
            visible: JarvisSettings.memories.length > 1
            label: qsTr("%1 memories").arg(JarvisSettings.memories.length)
            PushButton { objectName: "memoryDeleteAll"; text: qsTr("Delete All"); onClicked: confirm.ask(qsTr("Delete all memories?"), qsTr("Jarvis forgets everything it saved about you. You can\u2019t undo this."), qsTr("Delete All"), () => JarvisSettings.clearMemories()) }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Keep conversations")
            detail: qsTr("Conversations stay on this computer for the Jarvis app's history. Pinned ones are always kept.")
            PopupButton {
                objectName: "jarvisRetention"
                options: [{ value: 0, text: qsTr("Forever") }, { value: 30, text: qsTr("30 Days") },
                          { value: 90, text: qsTr("90 Days") }, { value: 365, text: qsTr("1 Year") }]
                value: JarvisSettings.historyDays
                onActivated: (v) => JarvisSettings.historyDays = v
            }
        }
    }

    SectionHeader { text: qsTr("MCP Servers") }
    Group {
        SettingRow {
            visible: JarvisSettings.mcpServers.length === 0
            label: qsTr("No MCP servers")
            detail: qsTr("MCP servers give Jarvis tools from other services (GitHub, Strava, Slack…).")
            icon: "puzzlepiece"
        }
        Repeater {
            model: JarvisSettings.mcpServers
            Column {
                id: srv
                required property var modelData
                required property int index
                width: parent ? parent.width : 0
                SettingRow {
                    topSeparator: srv.index > 0
                    label: srv.modelData.name
                    detail: srv.modelData.target
                    icon: "puzzlepiece"
                    iconColor: srv.modelData.state === "ready" ? "green" : srv.modelData.state === "error" ? "red" : "grey"
                    status: srv.modelData.state === "ready" ? qsTr("%n tool(s)", "", srv.modelData.tools.length)
                            : srv.modelData.state === "error" ? qsTr("Error") : srv.modelData.state === "off" ? qsTr("Off") : ""
                    statusColor: srv.modelData.state === "ready" ? Tokens.settingsStatusOn : Tokens.settingsStatusOff
                    PushButton {
                        objectName: "mcpRemove" + srv.index
                        text: qsTr("Remove\u2026")
                        onClicked: {
                            const name = srv.modelData.name
                            confirm.ask(qsTr("Remove \u201c%1\u201d?").arg(name), qsTr("Jarvis can\u2019t use this server\u2019s tools any more."), qsTr("Remove"),
                                        () => JarvisSettings.removeMcpServer(name))
                        }
                    }
                    Switch { checked: srv.modelData.enabled; onToggled: (v) => JarvisSettings.setMcpEnabled(srv.modelData.name, v) }
                }
                SettingRow {
                    visible: srv.modelData.error !== ""
                    topSeparator: true
                    indent: 1
                    label: srv.modelData.error
                }
                SettingRow {
                    topSeparator: true
                    indent: 1
                    label: qsTr("Read-only: use its tools without asking")
                    detail: srv.modelData.readOnly ? qsTr("Only for servers whose tools just look things up.")
                                                   : qsTr("Off: Jarvis asks before every call, showing the tool and its arguments.")
                    Switch {
                        objectName: "mcpReadOnly-" + srv.modelData.name
                        checked: srv.modelData.readOnly
                        onToggled: (v) => JarvisSettings.setMcpReadOnly(srv.modelData.name, v)
                    }
                }
            }
        }
    }
    FooterButtons {
        PushButton { objectName: "mcpAddOpen"; text: qsTr("Add Server\u2026"); onClicked: { pane.mcpAdded(); pane.mcpError = ""; addServer.open = true; pane.focusMcpName() } }
    }
    PaneSheet {
        id: addServer
        objectName: "mcpAddSheet"
        title: qsTr("Add an MCP server")
        message: qsTr("The command that starts it, or its URL.")
        acceptText: qsTr("Add")
        acceptEnabled: pane.mcpFilled
        onAccepted: {
            pane.mcpError = JarvisSettings.addMcpServer(pane.mcpFields.name || "", pane.mcpFields.target || "", false)
            if (pane.mcpError === "") open = false
        }
        Repeater {
            model: [{ id: "name", hint: qsTr("Name") }, { id: "target", hint: qsTr("Command or URL") }]
            Item {
                id: mcpField
                required property var modelData
                width: parent ? parent.width : 0
                height: Tokens.settingsJarvisFieldHeight
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.settingsJarvisFieldRadius
                    color: Tokens.settingsControl
                    border.width: 1
                    border.color: input.activeFocus ? Tokens.accent : Tokens.separator
                }
                TextInput {
                    id: input
                    objectName: "mcpAdd-" + mcpField.modelData.id
                    anchors { left: parent.left; right: parent.right; margins: Tokens.settingsJarvisFieldPadding; verticalCenter: parent.verticalCenter }
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                    clip: true
                    selectByMouse: true
                    activeFocusOnTab: true
                    onTextChanged: { const f = Object.assign({}, pane.mcpFields); f[mcpField.modelData.id] = text; pane.mcpFields = f }
                    Connections {
                        target: pane
                        function onMcpAdded() { input.text = "" }
                        function onFocusMcpName() { if (mcpField.modelData.id === "name") input.forceActiveFocus() }
                    }
                    Text {
                        visible: !input.text.length
                        anchors.verticalCenter: parent.verticalCenter
                        text: mcpField.modelData.hint
                        font: input.font
                        color: Tokens.labelTertiary
                    }
                }
            }
        }
        Text {
            visible: pane.mcpError !== ""
            width: parent ? parent.width : 0
            text: pane.mcpError
            font: Tokens.subheadlineStyleFont
            color: Tokens.jarvisDanger
            wrapMode: Text.WordWrap
        }
    }
    PaneSheet {   // "are you sure" for Remove… and Delete All
        id: confirm
        objectName: "confirmSheet"
        property var action: null
        function ask(t, m, ok, run) { title = t; message = m; acceptText = ok; action = run; open = true }
        onAccepted: { open = false; if (action) action() }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Jarvis asks before every MCP tool call unless you mark the server read-only. What servers return counts as outside content: actions it suggests always need your OK.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
