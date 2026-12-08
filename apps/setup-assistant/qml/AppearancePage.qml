import QtQuick
import ShelfKit
import ShelfSetup

// Light / Dark / Auto: shell.conf [Appearance] mode, the key System Settings > Appearance writes.
SetupPage {
    symbol: "circle.lefthalf.filled"
    title: qsTr("Choose Your Look")
    subtitle: qsTr("Light or Dark, or Auto to switch between them through the day. The desktop behind this window changes as you choose.")

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 24
        spacing: Tokens.setupAssistantModeTileGap
        Repeater {
            model: [{ v: "light", t: qsTr("Light") }, { v: "dark", t: qsTr("Dark") }, { v: "auto", t: qsTr("Auto") }]
            ChoiceTile {
                id: tile
                required property var modelData
                objectName: "appearance-" + modelData.v
                tileWidth: Tokens.setupAssistantModeTileWidth
                tileHeight: Tokens.setupAssistantModeTileHeight
                ringRadius: 10
                caption: modelData.t
                selected: ShellSettings.appearance === modelData.v
                onClicked: ShellSettings.appearance = modelData.v
                ModeArt { anchors.fill: parent; dark: tile.modelData.v === "dark"; visible: tile.modelData.v !== "auto" }
                Item {   // Auto: light on the left, dark on the right
                    anchors.fill: parent
                    visible: tile.modelData.v === "auto"
                    Item { width: parent.width / 2; height: parent.height; clip: true
                        ModeArt { width: tile.tileWidth; height: tile.tileHeight; dark: false } }
                    Item { x: parent.width / 2; width: parent.width / 2; height: parent.height; clip: true
                        ModeArt { x: -parent.x; width: tile.tileWidth; height: tile.tileHeight; dark: true } }
                }
            }
        }
    }
}
