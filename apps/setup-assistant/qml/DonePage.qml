import QtQuick
import ShelfKit
import ShelfSetup

// Finished: Get Started removes setup-assistant.pending, writes setup-assistant.done and quits (Main.qml).
SetupPage {
    symbol: "checkmark.circle.fill"
    title: qsTr("You're All Set")
    subtitle: qsTr("Shelf is ready to use. Everything you chose here can be changed at any time in System Settings.")
    continueText: qsTr("Get Started")

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 18
        width: parent.width * 0.7
        spacing: 0
        Repeater {
            model: [
                { s: "circle.lefthalf.filled", t: ShellSettings.appearance === "auto" ? qsTr("Auto appearance")
                                                 : ShellSettings.appearance === "light" ? qsTr("Light appearance") : qsTr("Dark appearance") },
                { s: "paintpalette", t: qsTr("%1 accent").arg(ShellSettings.accentColor.charAt(0).toUpperCase() + ShellSettings.accentColor.slice(1)) },
                { s: "keyboard", t: SetupAssistant.keyboardLayout === "pc" ? qsTr("PC keyboard: Alt acts as Cmd")
                                    : SetupAssistant.keyboardLayout === "mac" ? qsTr("Mac keyboard")
                                    : SetupAssistant.keyboardLayout === "off" ? qsTr("No key remapping") : qsTr("Custom keyboard layout") },
                { s: "gearshape", t: qsTr("System Settings is in the Dock") }
            ]
            Item {
                required property var modelData
                width: parent.width; height: 34
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 12
                    SFSymbol { name: modelData.s; pointSize: 13; color: Tokens.accent; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: modelData.t; font: Tokens.bodyFont; color: Tokens.labelPrimary; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
    }
}
