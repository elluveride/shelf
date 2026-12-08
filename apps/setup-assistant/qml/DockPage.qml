import QtQuick
import ShelfKit
import ShelfSetup

// Dock size and magnification: shell.conf [Dock] size / magnification / magnifiedSize, the keys and slider mapping
// of System Settings > Desktop & Dock. Position is shown disabled, as in Settings (the Dock is bottom-only).
SetupPage {
    id: page
    symbol: "menubar.dock.rectangle"
    title: qsTr("Set Up Your Dock")
    subtitle: qsTr("The Dock at the bottom of the screen holds your apps. Make it the size you like; magnification enlarges icons under the pointer.")
    readonly property real minSize: Tokens.dockIconMin
    readonly property real maxSize: Tokens.dockIconMax
    readonly property real size: ShellSettings.dockSize > 0 ? ShellSettings.dockSize : Tokens.dockIconSize
    readonly property real magSize: ShellSettings.dockMagnifiedSize > 0 ? ShellSettings.dockMagnifiedSize : Tokens.dockMagnifiedMax
    readonly property real magOffZone: 0.06

    Column {
        width: parent.width
        y: 16
        spacing: Tokens.settingsGroupGap
        Group {
            Item {
                width: parent.width
                height: 76
                Row {
                    x: Tokens.settingsGroupPadding + 6; y: 14
                    spacing: 36
                    readonly property real half: (parent.width - 2 * x - spacing) / 2
                    Column {
                        width: parent.half; spacing: 8
                        Text { text: qsTr("Size"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                        Slider {
                            objectName: "dockSizeSlider"
                            width: parent.width
                            value: (page.size - page.minSize) / (page.maxSize - page.minSize)
                            ticks: [0, 1]
                            labels: [{ at: 0, text: qsTr("Small") }, { at: 1, text: qsTr("Large") }]
                            onMoved: (v) => ShellSettings.dockSize = Math.round(page.minSize + v * (page.maxSize - page.minSize))
                        }
                    }
                    Column {
                        width: parent.half; spacing: 8
                        Text { text: qsTr("Magnification"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                        Slider {
                            objectName: "dockMagnificationSlider"
                            width: parent.width
                            value: ShellSettings.dockMagnification
                                   ? page.magOffZone + (1 - page.magOffZone) * (page.magSize - page.minSize) / (page.maxSize - page.minSize) : 0
                            ticks: [0, page.magOffZone, 1]
                            labels: [{ at: 0, text: qsTr("Off") }, { at: page.magOffZone + 0.07, text: qsTr("Small") }, { at: 1, text: qsTr("Large") }]
                            onMoved: (v) => {
                                if (v < page.magOffZone / 2) {
                                    ShellSettings.dockMagnification = false
                                    return
                                }
                                const f = Math.max(0, (v - page.magOffZone) / (1 - page.magOffZone))
                                ShellSettings.dockMagnifiedSize = Math.round(page.minSize + f * (page.maxSize - page.minSize))
                                ShellSettings.dockMagnification = true
                            }
                        }
                    }
                }
            }
        }
        Group {
            SettingRow {
                label: qsTr("Position on screen")
                detail: qsTr("Shelf's Dock is always at the bottom for now.")
                enabled: false
                PopupButton { value: qsTr("Bottom") }
            }
        }
    }
}
