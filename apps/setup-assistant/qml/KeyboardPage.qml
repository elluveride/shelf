import QtQuick
import ShelfKit
import ShelfSetup

// Keyboard: which key acts as Command (keyd, system-wide). Choosing runs `pkexec shelf-keyd-layout <pc|mac|off>`,
// which copies /usr/share/shelf/keyd/<layout>.conf to /etc/keyd/shelf.conf. Without pkexec the command is shown.
SetupPage {
    id: page
    symbol: "keyboard"
    title: qsTr("Keyboard")
    subtitle: qsTr("Shelf gives your keyboard a Mac's Command key, so ⌘C, ⌘V and ⌘Q work as they do on a Mac. Which keyboard do you use?")
    readonly property bool usable: SetupAssistant.keydLayoutsInstalled && SetupAssistant.canChangeKeyboard && !SetupAssistant.keyboardBusy

    Column {
        width: parent.width
        y: 12
        spacing: 18
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Tokens.setupAssistantKeyboardTileGap
            Repeater {
                model: [
                    { v: "pc", t: qsTr("PC Keyboard"), d: qsTr("Alt acts as Cmd"),
                      keys: [{ t: "ctrl", w: 1, cmd: false }, { t: "win", w: 1, cmd: false }, { t: "alt", w: 1.25, cmd: true }] },
                    { v: "mac", t: qsTr("Mac Keyboard"), d: qsTr("⌘ works as printed"),
                      keys: [{ t: "control", w: 1, cmd: false }, { t: "option", w: 1, cmd: false }, { t: "command", w: 1.25, cmd: true }] },
                    { v: "off", t: qsTr("Off"), d: qsTr("No key remapping"),
                      keys: [{ t: "ctrl", w: 1, cmd: false }, { t: "win", w: 1, cmd: false }, { t: "alt", w: 1.25, cmd: false }] }
                ]
                Column {
                    id: choice
                    required property var modelData
                    spacing: 2
                    ChoiceTile {
                        objectName: "keyboard-" + choice.modelData.v
                        tileWidth: Tokens.setupAssistantKeyboardTileWidth
                        tileHeight: Tokens.setupAssistantKeyboardTileHeight
                        ringRadius: 8
                        caption: choice.modelData.t
                        enabled: page.usable
                        opacity: SetupAssistant.keydLayoutsInstalled && SetupAssistant.canChangeKeyboard ? 1 : 0.45
                        selected: SetupAssistant.keyboardLayout === choice.modelData.v
                        onClicked: if (!selected) SetupAssistant.setKeyboard(choice.modelData.v)
                        KeyboardArt { anchors.fill: parent; keys: choice.modelData.keys }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: choice.modelData.d
                        font: Tokens.subheadlineStyleFont
                        color: Tokens.labelTertiary
                    }
                }
            }
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            font: Tokens.subheadlineStyleFont
            color: SetupAssistant.keyboardError !== "" ? Tokens.trafficClose : Tokens.labelSecondary
            text: SetupAssistant.keyboardBusy ? qsTr("Waiting for your administrator password…")
                : !SetupAssistant.keydLayoutsInstalled ? qsTr("The shelf-keyd package isn't installed, so there's nothing to switch.")
                : SetupAssistant.keyboardError !== "" ? SetupAssistant.keyboardError
                : SetupAssistant.keyboardLayout === "custom" ? qsTr("/etc/keyd/shelf.conf has been edited by hand. Choosing a keyboard replaces it.")
                : qsTr("This applies to everyone on this computer and asks for an administrator password.")
        }
        TextEdit {   // the manual command, selectable, when Shelf can't elevate itself
            visible: SetupAssistant.keydLayoutsInstalled && !SetupAssistant.canChangeKeyboard
            anchors.horizontalCenter: parent.horizontalCenter
            readOnly: true
            selectByMouse: true
            text: SetupAssistant.keyboardCommand("pc")
            font.family: Tokens.fontFamilyMono
            font.pixelSize: 12
            color: Tokens.labelPrimary
        }
    }
}
