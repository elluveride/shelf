import QtQuick
import ShelfKit
import ShelfSettings

// Jarvis > On this computer: what is missing until a model can answer, each with its next step, then the model and what it can do.
// Installing, starting and downloading happen in Terminal, where the command is shown and he types his own password.
Column {
    id: local
    readonly property string st: JarvisSettings.localState
    readonly property string step: JarvisSettings.accountStep
    readonly property bool waiting: step.startsWith("ollama")
    readonly property var chosen: JarvisSettings.localChosen
    readonly property bool there: chosen.name !== undefined
    property bool looked: false     // Check Again found the same: say so, or the button seems dead
    spacing: Tokens.settingsGroupGap

    function list(names) {
        return names.length > 6 ? qsTr("%1 and %n more", "", names.length - 6).arg(names.slice(0, 6).join(", ")) : names.join(", ")
    }
    readonly property string can: {
        if (!there)
            return ""
        const out = [chosen.tools ? qsTr("Can use Jarvis' tools.") : qsTr("Can only talk: this model can't use tools, so Jarvis can't open, change or look up anything with it. Timers, volume and opening apps still work."),
                     chosen.pictures ? qsTr("Sees pictures.") : qsTr("Can't see pictures.")]
        if (chosen.tools && chosen.leftOut.length > 0)
            out.push(qsTr("Left out, because the model has too little room: %1.").arg(list(chosen.leftOut)))
        out.push(qsTr("No web search."))
        return out.join(" ")
    }

    SectionHeader { text: qsTr("On This Computer") }
    Group {
        SettingRow {    // what is missing
            objectName: "jarvisLocalStep"
            visible: local.st !== "ready"
            label: local.st === "checking" ? qsTr("Looking for Ollama…")
                 : local.st === "noAgent" ? qsTr("Jarvis isn't running")
                 : local.st === "notInstalled" ? qsTr("Ollama isn't installed")
                 : local.st === "notRunning" ? qsTr("Ollama isn't running")
                 : local.st === "noModels" ? qsTr("Ollama has no model yet") : qsTr("Ollama isn't answering")
            detail: local.waiting ? qsTr("Follow along in the Terminal window. This page updates when it's done.")
                  : JarvisSettings.localNote !== "" ? JarvisSettings.localNote
                  : local.looked && local.st === "notInstalled" ? qsTr("Ollama still isn't on this computer.")
                  : local.looked && local.st === "notRunning" ? qsTr("Ollama still isn't running.")
                  : local.st === "noAgent" ? qsTr("It starts with your Shelf session. To start it now, run systemctl --user start shelf-agent in Terminal.")
                  : local.st === "notInstalled" ? qsTr("Ollama is a free app that runs AI models on this computer, without an account.")
                  : local.st === "notRunning" ? qsTr("Start it once, and from then on it starts with the computer.")
                  : local.st === "noModels" ? qsTr("A model is the part that thinks: one large file. “%1” (5.2 GB) is a good first one, because it can use Jarvis' tools. “qwen3:1.7b” (1.4 GB) is quicker and makes more mistakes.").arg(JarvisSettings.firstLocalModel)
                  : local.st === "error" ? JarvisSettings.localMessage : ""
            icon: "arrow.down.circle"
            iconColor: "orange"
            PushButton {
                objectName: "jarvisLocalCheck"
                visible: local.st !== "checking" && !local.waiting
                text: qsTr("Check Again")
                onClicked: { local.looked = true; JarvisSettings.checkLocal() }
            }
            PushButton {
                objectName: "jarvisLocalNext"
                visible: ["notInstalled", "notRunning", "noModels"].includes(local.st)
                primary: true
                enabled: local.step === ""
                text: local.waiting ? qsTr("Waiting…") : local.st === "notInstalled" ? qsTr("Install…") : local.st === "notRunning" ? qsTr("Start…") : qsTr("Get a Model…")
                onClicked: {
                    if (local.st === "notInstalled") installSheet.open = true
                    else if (local.st === "notRunning") JarvisSettings.startOllama()
                    else modelSheet.ask()
                }
            }
        }
        SettingRow {
            objectName: "jarvisLocalModelRow"
            visible: local.st === "ready"
            label: qsTr("Model")
            detail: local.waiting ? qsTr("Follow along in the Terminal window. This page updates when it's done.")
                  : JarvisSettings.localNote !== "" ? JarvisSettings.localNote
                  : !local.there && JarvisSettings.model !== "" ? qsTr("Ollama doesn't have “%1” any more. Choose another one.").arg(JarvisSettings.model)
                  : qsTr("Larger models understand more and answer more slowly.")
            PopupButton {
                objectName: "jarvisLocalModel"
                Accessible.name: qsTr("Model")
                options: JarvisSettings.modelOptions
                value: JarvisSettings.model
                onActivated: (v) => JarvisSettings.model = v
            }
            PushButton { objectName: "jarvisLocalAnother"; enabled: local.step === ""; text: qsTr("Get Another…"); onClicked: modelSheet.ask() }
        }
        SettingRow {
            objectName: "jarvisLocalCan"
            visible: local.st === "ready" && local.there
            label: qsTr("What it can do")
            detail: local.can
            PushButton { objectName: "jarvisLocalTry"; text: qsTr("Ask Jarvis…"); onClicked: JarvisSettings.openJarvis() }
        }
        SettingRow {
            objectName: "jarvisLocalRoom"
            visible: local.st === "ready" && local.there && local.chosen.canHaveRoom === true
            label: qsTr("Little room to think")
            detail: qsTr("Ollama lets this model read about %1 pages at once, so it forgets the start of long conversations. Make Room adds a copy that reads more. It downloads nothing and needs more memory while it runs.")
                    .arg(Math.round((local.chosen.window || 0) / 500))
            PushButton { objectName: "jarvisLocalMakeRoom"; enabled: !JarvisSettings.localBusy; text: JarvisSettings.localBusy ? qsTr("Waiting…") : qsTr("Make Room"); onClicked: JarvisSettings.giveRoom() }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("What you ask stays on this computer, also when the model fails: Jarvis then says so and never asks Claude instead. Conversations held here aren't sent to Claude later. MCP servers you added still get what their tools need. Small models make more mistakes; Jarvis asks before it changes anything, as always.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }

    component Command: Rectangle {
        property alias text: field.text
        width: parent ? parent.width : 0
        height: field.height + 2 * Tokens.settingsJarvisFieldPadding
        radius: Tokens.settingsJarvisFieldRadius
        color: Tokens.settingsControl
        border.width: 1
        border.color: Tokens.separator
        TextEdit {      // selectable, read-only
            id: field
            x: Tokens.settingsJarvisFieldPadding; y: x
            width: parent.width - 2 * x
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            font.family: Tokens.fontFamilyMono
            font.pixelSize: Tokens.subheadlineStyleFont.pixelSize
            color: Tokens.labelPrimary
        }
    }
    component Note: Text {
        width: parent ? parent.width : 0
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
    PaneSheet {
        id: installSheet
        objectName: "jarvisOllamaSheet"
        title: qsTr("Install Ollama?")
        message: qsTr("Terminal runs this command and asks for your password. It also installs all waiting updates, because Arch needs both together.")
        acceptText: qsTr("Install")
        onAccepted: { open = false; local.looked = false; JarvisSettings.installOllama() }
        Command { objectName: "jarvisOllamaCommand"; text: JarvisSettings.ollamaInstallCommand }
        Note { text: qsTr("With this package the processor does the work. To use the graphics card, add “ollama-cuda” (NVIDIA's own driver), “ollama-rocm” (AMD) or “ollama-vulkan” (others). ollama-vulkan with the nouveau driver is untested and may freeze the screen.") }
    }
    PaneSheet {
        id: modelSheet
        objectName: "jarvisModelSheet"
        property string wrong: ""
        function ask() { wrong = ""; if (nameField.text === "") nameField.text = JarvisSettings.firstLocalModel; open = true; nameField.focusInput() }
        title: qsTr("Get a Model")
        message: qsTr("Terminal downloads it with Ollama. Models that can use Jarvis' tools are listed at ollama.com/search?c=tools; the size there is about the memory it needs.")
        acceptText: qsTr("Download")
        acceptEnabled: nameField.text.trim() !== ""
        onAccepted: { wrong = JarvisSettings.getModel(nameField.text); if (wrong === "") open = false }
        SheetField { id: nameField; inputName: "jarvisModelName"; label: qsTr("Name:"); placeholder: JarvisSettings.firstLocalModel; onAccepted: modelSheet.accepted() }
        Note { visible: modelSheet.wrong !== ""; text: modelSheet.wrong; color: Tokens.jarvisDanger }
    }
}
