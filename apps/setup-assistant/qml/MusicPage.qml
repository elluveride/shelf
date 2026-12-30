import QtQuick
import ShelfKit
import ShelfSetup

// Which service is behind the one app Music: shell.conf [Music] service, the key of System Settings > Desktop & Dock > Music.
// Asked only where Shelf is new ([Music] service=ask, written by shelf-firstrun). A service whose app is missing is chosen once
// that is installed (MusicSetup).
SetupPage {
    id: page
    symbol: "music.note"
    title: qsTr("Choose Your Music Service")
    subtitle: qsTr("It becomes the Music app: in the Dock, in the menu bar, on the media keys and in Now Playing. Each service keeps its own look.")
    readonly property string choice: MusicSetup.wanted !== "" ? MusicSetup.wanted : ShellSettings.musicServiceOpen ? "" : ShellSettings.musicService
    canContinue: MusicSetup.busy || (MusicSetup.wanted === "" && choice !== "")

    Column {
        width: parent.width
        spacing: Tokens.settingsGroupGap
        Group {
            Item {
                width: parent.width
                height: rows.height + 2 * rows.y
                Column {
                    id: rows
                    x: Tokens.settingsGroupPadding; y: Tokens.settingsGroupPadding
                    width: parent.width - 2 * x
                    spacing: Tokens.settingsGroupPadding
                    enabled: !MusicSetup.busy
                    Repeater {
                        model: [
                            { v: "youtube", t: qsTr("YouTube Music"), d: qsTr("The web player in a window of its own, with lyrics.") },
                            { v: "spotify", t: qsTr("Spotify"), d: qsTr("Spotify\u2019s own app.") },
                            { v: "apple", t: qsTr("Apple Music"), d: qsTr("The web player in a window of its own. It needs Google\u2019s Widevine, which Zen Browser loads by itself.") },
                            { v: "none", t: qsTr("None"), d: qsTr("No Music app.") }
                        ].filter((m) => m.v !== "apple" || MusicSetup.offersApple)
                        RadioRow {
                            required property var modelData
                            objectName: "music-" + modelData.v
                            label: modelData.t
                            detail: modelData.d
                            checked: page.choice === modelData.v
                            onChosen: MusicSetup.choose(modelData.v)
                        }
                    }
                }
            }
        }
        MusicInstall { setup: MusicSetup }
    }
}
