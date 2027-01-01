import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility > VoiceOver: Orca, which the shell starts and ends (shell/backend/speech.h)
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    ExtraPackages { id: orca; packages: ["extra/orca", "extra/espeak-ng"]; files: ["orca"] }

    ExtraInstall {
        extra: orca; what: qsTr("Orca")
        about: qsTr("VoiceOver uses Orca, a screen reader that doesn\u2019t come with Shelf, and the voice of eSpeak NG.")
    }
    Group {
        SettingRow {
            label: qsTr("VoiceOver")
            detail: qsTr("Speaks what is on the screen and what you type. Press \u2318F5 to turn it on or off anywhere.")
            enabled: orca.installed
            Switch { objectName: "voiceOver"; checked: ShellSettings.voiceOver; onToggled: (v) => ShellSettings.voiceOver = v }
        }
        SettingRow {
            visible: orca.installed
            label: qsTr("Voice, speed and keys")
            detail: qsTr("These are in Orca\u2019s own settings: press Insert-Space while VoiceOver is on.")
        }
    }
}
