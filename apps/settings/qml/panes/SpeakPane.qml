import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility > Read & Speak: speech-dispatcher reads the selected text (shell/backend/speech.h)
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    ExtraPackages { id: voice; packages: ["extra/speech-dispatcher", "extra/espeak-ng"]; files: ["spd-say", "espeak-ng"] }

    ExtraInstall {
        extra: voice; what: qsTr("Speech")
        about: qsTr("Reading aloud needs Speech Dispatcher and the voice of eSpeak NG. They don\u2019t come with Shelf.")
    }
    Group {
        enabled: voice.installed
        SettingRow {
            label: qsTr("Speak selection")
            detail: qsTr("Select text in any app and press \u2325Esc to hear it. Press it again to stop.")
            enabled: voice.installed
            Switch { objectName: "speakSelection"; checked: ShellSettings.speakSelection; onToggled: (v) => ShellSettings.speakSelection = v }
        }
        SettingRow {
            label: qsTr("Speaking rate")
            enabled: voice.installed
            PopupButton {
                objectName: "speechRate"
                options: [{ value: -50, text: qsTr("Slow") }, { value: 0, text: qsTr("Normal") }, { value: 35, text: qsTr("Fast") }, { value: 70, text: qsTr("Very Fast") }]
                value: ShellSettings.speechRate
                onActivated: (v) => ShellSettings.speechRate = v
            }
            PushButton {
                objectName: "voiceSample"
                text: qsTr("Play Sample")
                onClicked: Accessibility.playVoiceSample(qsTr("This is how selected text sounds."), ShellSettings.speechRate)
            }
        }
    }
}
