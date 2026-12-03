import QtQuick
import ShelfKit
import ShelfSettings

// Desktop & Dock. Size, Magnification and the Downloads stack options are live Shelf settings; the rest of
// macOS's list is shown disabled until the shell supports it.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    readonly property real minSize: Tokens.dockIconMin
    readonly property real maxSize: Tokens.dockIconMax
    readonly property real size: ShellSettings.dockSize > 0 ? ShellSettings.dockSize : Tokens.dockIconSize
    readonly property real magSize: ShellSettings.dockMagnifiedSize > 0 ? ShellSettings.dockMagnifiedSize : Tokens.dockMagnifiedMax
    // the magnification slider's left end is "Off"; "Small" starts a little to the right (macOS layout)
    readonly property real magOffZone: 0.06

    SectionHeader { text: qsTr("Dock"); first: true }
    Group {
        Item {
            width: parent.width
            height: 68
            Row {
                x: Tokens.settingsGroupPadding; y: 10
                spacing: 28
                readonly property real half: (parent.width - 2 * Tokens.settingsGroupPadding - spacing) / 2
                Column {
                    width: parent.half; spacing: 6
                    Text { text: qsTr("Size"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    Slider {
                        width: parent.width
                        value: (pane.size - pane.minSize) / (pane.maxSize - pane.minSize)
                        ticks: [0, 1]
                        labels: [{ at: 0, text: qsTr("Small") }, { at: 1, text: qsTr("Large") }]
                        onMoved: (v) => ShellSettings.dockSize = Math.round(pane.minSize + v * (pane.maxSize - pane.minSize))
                    }
                }
                Column {
                    width: parent.half; spacing: 6
                    Text { text: qsTr("Magnification"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    Slider {
                        width: parent.width
                        value: ShellSettings.dockMagnification
                               ? pane.magOffZone + (1 - pane.magOffZone) * (pane.magSize - pane.minSize) / (pane.maxSize - pane.minSize) : 0
                        ticks: [0, pane.magOffZone, 1]
                        labels: [{ at: 0, text: qsTr("Off") }, { at: pane.magOffZone + 0.07, text: qsTr("Small") }, { at: 1, text: qsTr("Large") }]
                        onMoved: (v) => {
                            if (v < pane.magOffZone / 2) {
                                ShellSettings.dockMagnification = false
                                return
                            }
                            const f = Math.max(0, (v - pane.magOffZone) / (1 - pane.magOffZone))
                            ShellSettings.dockMagnifiedSize = Math.round(pane.minSize + f * (pane.maxSize - pane.minSize))
                            ShellSettings.dockMagnification = true
                        }
                    }
                }
            }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Dock position on screen")
            enabled: false
            PopupButton { value: qsTr("Bottom") }
        }
        SettingRow {
            label: qsTr("Minimized window animation")
            enabled: false
            PopupButton { value: qsTr("Genie Effect") }
        }
        SettingRow {
            label: qsTr("Window title bar double-click action")
            enabled: false
            PopupButton { value: qsTr("Zoom") }
        }
        SettingRow {
            label: qsTr("Minimize windows into application icon")
            enabled: false
            Switch { checked: false }
        }
    }
    Group {
        SettingRow { label: qsTr("Automatically hide and show the Dock"); enabled: false; Switch { checked: false } }
        SettingRow { label: qsTr("Animate opening applications"); enabled: false; Switch { checked: true } }
        SettingRow { label: qsTr("Show indicators for open applications"); enabled: false; Switch { checked: true } }
        SettingRow { label: qsTr("Show suggested and recent apps in Dock"); enabled: false; Switch { checked: false } }
    }

    // Shelf: the Downloads stack's options (macOS keeps these in the stack's Dock menu; both edit the same keys)
    SectionHeader { text: qsTr("Downloads Stack") }
    Group {
        FolderStack { id: downloads; stackId: "downloads" }
        Connections {   // the Dock's own stack menu edits the same keys
            target: ShellSettings
            function onChanged() { downloads.reloadOptions() }
        }
        SettingRow {
            label: qsTr("Sort by")
            PopupButton {
                options: [{ value: "name", text: qsTr("Name") }, { value: "added", text: qsTr("Date Added") },
                          { value: "modified", text: qsTr("Date Modified") }, { value: "created", text: qsTr("Date Created") },
                          { value: "kind", text: qsTr("Kind") }]
                value: downloads.sortBy
                onActivated: (v) => downloads.sortBy = v
            }
        }
        SettingRow {
            label: qsTr("Display as")
            PopupButton {
                options: [{ value: "stack", text: qsTr("Stack") }, { value: "folder", text: qsTr("Folder") }]
                value: downloads.displayAs
                onActivated: (v) => downloads.displayAs = v
            }
        }
        SettingRow {
            label: qsTr("View content as")
            PopupButton {
                options: [{ value: "automatic", text: qsTr("Automatic") }, { value: "fan", text: qsTr("Fan") },
                          { value: "grid", text: qsTr("Grid") }, { value: "list", text: qsTr("List") }]
                value: downloads.viewAs
                onActivated: (v) => downloads.viewAs = v
            }
        }
    }

    SectionHeader { text: qsTr("Desktop & Stage Manager") }
    Group {
        SettingRow { label: qsTr("Show items"); enabled: false; PopupButton { value: qsTr("On Desktop") } }
        SettingRow {
            label: qsTr("Click wallpaper to show desktop")
            detail: qsTr("Click wallpaper to move windows out of the way, revealing your desktop items and widgets.")
            enabled: false
            PopupButton { value: qsTr("Always") }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Stage Manager")
            detail: qsTr("Stage Manager arranges your recent windows into a single strip for reduced clutter and quick access.")
            enabled: false
            Switch { checked: false }
        }
    }
}
