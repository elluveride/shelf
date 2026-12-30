import QtQuick
import ShelfKit
import ShelfSettings

// Jarvis (Siri's pane, IDEA.md 7.5): on/off, how it runs (Claude plan, API key, a model on this computer), API key (Secret Service only), monthly spend cap and this month's
// usage, voice (push-to-talk and what it needs), screen awareness, personality (editable system prompt), memory (every saved fact,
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

    HeroCard {
        symbol: "jarvis"; tint: "indigo"
        title: qsTr("Jarvis")
        text: JarvisSettings.usingLocal
              ? qsTr("Ask in Spotlight or with the menu bar button. A model on this computer answers; nothing goes to Claude.")
              : qsTr("Ask in Spotlight or with the menu bar button. Volume, brightness, timers, Dark Mode, Wi-Fi, Bluetooth and opening apps run on this computer; everything else goes to Claude Opus 5.5.")
    }

    Group {
        SettingRow {
            label: qsTr("Jarvis")
            detail: qsTr("Turn off to stop every request, including the local ones.")
            Switch { objectName: "jarvisEnabled"; checked: JarvisSettings.enabled; onToggled: (v) => JarvisSettings.enabled = v }
        }
        SettingRow {
            label: qsTr("Run Jarvis")
            detail: qsTr("Counts for Spotlight, the Jarvis app, voice and Write with Jarvis.")
            PopupButton {
                objectName: "jarvisRunMode"
                Accessible.name: qsTr("Run Jarvis")
                options: [{ value: "claude", text: qsTr("With your Claude plan") }, { value: "apiKey", text: qsTr("With an Anthropic API key") },
                          { value: "local", text: qsTr("On this computer (Ollama)") }]
                value: JarvisSettings.runMode
                onActivated: (v) => JarvisSettings.runMode = v
            }
        }
    }

    JarvisLocal {
        visible: JarvisSettings.usingLocal
        width: parent.width
    }

    // Claude account (default without an API key): Jarvis runs on the owner's Claude plan through the official Claude
    // Code CLI. This pane only shows `claude auth status` and opens Terminal on Anthropic's installer, `claude update` or
    // `claude auth login`; the browser sign-in is the user's, and the credentials stay with Claude Code.
    SectionHeader { visible: JarvisSettings.usingClaude; text: account.setup ? qsTr("Set Up Jarvis") : qsTr("Claude Account") }
    Group {   // setting up: two steps, each with one button and what to do when it went wrong
        id: account
        visible: JarvisSettings.usingClaude
        readonly property string st: JarvisSettings.claudeState
        readonly property string step: JarvisSettings.accountStep
        readonly property bool setup: JarvisSettings.usingClaude && st !== "signedIn" && st !== "checking"
        property bool looked: false   // Check Again found nothing: say so, or the button seems dead
        readonly property bool installed: st === "signedOut" || st === "signedIn"
        SettingRow {
            id: installRow
            objectName: "jarvisStepInstall"
            visible: account.setup
            label: account.installed ? qsTr("1. Claude Code is installed")
                 : account.st === "outdated" ? qsTr("1. Update Claude Code")
                 : account.st === "error" ? qsTr("1. Repair Claude Code") : qsTr("1. Install Claude Code")
            detail: account.step === "install" || account.step === "update" ? qsTr("Follow along in the Terminal window. This page updates when it's done.")
                  : account.installed ? qsTr("Version %1").arg(JarvisSettings.claudeVersion)
                  : JarvisSettings.claudeMessage !== "" ? JarvisSettings.claudeMessage
                  : account.st === "outdated" ? qsTr("Version %1 is too old for Jarvis. Updating takes about a minute.").arg(JarvisSettings.claudeVersion)
                  : account.looked && account.st === "notInstalled" ? qsTr("Claude Code still isn't on this computer.")
                  : qsTr("Anthropic's free app that connects Jarvis to your Claude plan. It takes about a minute, no password needed.")
            icon: account.installed ? "checkmark" : "arrow.down.circle"
            iconColor: account.installed ? "green" : "orange"
            PushButton {
                objectName: "jarvisCheckAgain"
                visible: !account.installed && account.step === ""
                text: qsTr("Check Again")
                onClicked: { account.looked = true; JarvisSettings.checkClaude() }
            }
            PushButton {
                objectName: "jarvisInstall"
                visible: !account.installed
                primary: true
                enabled: account.step === ""
                text: account.step === "install" || account.step === "update" ? qsTr("Waiting…")
                    : account.st === "outdated" ? qsTr("Update…") : qsTr("Install…")
                onClicked: account.st === "outdated" ? JarvisSettings.updateClaude() : installSheet.open = true
            }
        }
        SettingRow {
            objectName: "jarvisStepSignIn"
            visible: account.setup
            enabled: account.st === "signedOut"
            label: qsTr("2. Sign in to Claude")
            detail: account.step === "signIn" ? qsTr("Finish in your browser. If it didn't open, use the link in the Terminal window.")
                  : account.st === "signedOut" && JarvisSettings.claudeMessage !== "" ? JarvisSettings.claudeMessage
                  : qsTr("Your browser opens; sign in with your Claude Pro or Max account and choose Authorize. No API key or bill.")
            icon: "person.crop.circle.fill"
            iconColor: "indigo"
            PushButton {
                objectName: "jarvisSignIn"
                primary: account.st === "signedOut"
                enabled: account.st === "signedOut" && account.step === ""
                text: account.step === "signIn" ? qsTr("Waiting…") : qsTr("Sign In…")
                onClicked: JarvisSettings.signIn()
            }
        }
        SettingRow {   // done (or still looking)
            objectName: "jarvisClaudeRow"
            visible: account.st === "signedIn" || account.st === "checking"
            label: account.st === "checking" ? qsTr("Checking…")
                 : JarvisSettings.claudeEmail ? qsTr("Signed in as %1").arg(JarvisSettings.claudeEmail) : qsTr("Signed in to Claude")
            detail: account.st === "checking" ? ""
                  : JarvisSettings.claudePlan ? qsTr("Claude %1 · Jarvis uses your plan's usage limits").arg(JarvisSettings.claudePlan)
                                              : qsTr("Jarvis uses your plan's usage limits")
            icon: account.st === "signedIn" ? "checkmark" : "person.crop.circle.fill"
            iconColor: account.st === "signedIn" ? "green" : "indigo"
            PushButton {
                objectName: "jarvisSignOut"
                visible: account.st === "signedIn"
                text: qsTr("Sign Out")
                onClicked: JarvisSettings.signOut()
            }
            PushButton {
                objectName: "jarvisTry"
                visible: account.st === "signedIn" && JarvisSettings.usingClaude
                text: qsTr("Ask Jarvis…")
                onClicked: JarvisSettings.openJarvis()
            }
        }
    }
    PaneSheet {   // what Install… runs, before it runs
        id: installSheet
        objectName: "jarvisInstallSheet"
        title: qsTr("Install Claude Code?")
        message: qsTr("Terminal downloads and runs Anthropic's own installer, for your account only:")
        acceptText: qsTr("Install")
        onAccepted: { open = false; JarvisSettings.installClaude() }
        onOpenChanged: copyButton.copied = false
        Item {
            width: parent ? parent.width : 0
            height: Tokens.settingsJarvisFieldHeight
            Rectangle {
                width: parent.width - copyButton.width - Tokens.settingsTrailSpacing
                height: parent.height
                radius: Tokens.settingsJarvisFieldRadius
                color: Tokens.settingsControl
                border.width: 1
                border.color: Tokens.separator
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
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                text: copied ? qsTr("Copied") : qsTr("Copy")
                onClicked: { installField.selectAll(); installField.copy(); installField.deselect(); copied = true }
            }
        }
        Text {
            width: parent ? parent.width : 0
            text: qsTr("Prefer a package? Install “%1” from the AUR, then choose Check Again.").arg(JarvisSettings.aurPackage)
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.WordWrap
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
        visible: JarvisSettings.runMode === "apiKey"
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
        visible: !JarvisSettings.usingLocal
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

    SectionHeader { text: JarvisSettings.runMode === "apiKey" ? qsTr("Spending") : qsTr("Usage") }
    Group {
        SettingRow {
            visible: JarvisSettings.runMode === "apiKey"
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
                visible: JarvisSettings.runMode !== "apiKey"
                anchors.verticalCenter: parent.verticalCenter
                text: JarvisSettings.usingLocal ? qsTr("Free on this computer") : qsTr("Included with your Claude plan")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
            Column {
                visible: JarvisSettings.runMode === "apiKey"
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
                Scroller { of: promptView }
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

    SectionHeader { text: qsTr("Screen") }
    Group {
        SettingRow {
            label: qsTr("Let Jarvis see the front window")
            detail: qsTr("When you ask from Spotlight, the menu bar or by voice, a picture and the text of the window in front go along with your question. Never at any other time, and Jarvis says what it shared.")
            Switch { objectName: "jarvisScreen"; checked: JarvisSettings.screenAwareness; onToggled: (v) => JarvisSettings.screenAwareness = v }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Shelf doesn't save the picture or the text. No picture is sent when a password field is showing, and nothing at all from password apps, a locked screen, or windows Jarvis can't check. Apps that were already open may need a restart first.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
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
        destructive: true
        alert: true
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
