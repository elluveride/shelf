import QtQuick
import ShelfKit
import ShelfSettings

// Desktop & Dock. Size, Magnification, position, auto-hide, minimize-into-icon, recent apps, indicators, the launch
// bounce and the Downloads stack options are live Shelf settings; the minimize animation and the title bar
// double-click are KWin's (WindowManager backend). What the shell can't do yet is shown dimmed with the reason on hover.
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
            PopupButton {
                options: [{ value: "left", text: qsTr("Left") }, { value: "bottom", text: qsTr("Bottom") },
                          { value: "right", text: qsTr("Right") }]
                value: ShellSettings.dockPosition
                onActivated: (v) => ShellSettings.dockPosition = v
            }
        }
        SettingRow {
            label: qsTr("Minimized window animation")
            PopupButton {
                options: [{ value: "genie", text: qsTr("Genie Effect") }, { value: "scale", text: qsTr("Scale Effect") },
                          { value: "none", text: qsTr("None") }]
                value: WindowManager.minimizeEffect
                onActivated: (v) => WindowManager.setMinimizeEffect(v)
            }
        }
        SettingRow {
            label: qsTr("Window title bar double-click action")
            PopupButton {
                options: [{ value: "zoom", text: qsTr("Zoom") }, { value: "minimize", text: qsTr("Minimize") },
                          { value: "none", text: qsTr("Do Nothing") }]
                value: WindowManager.titlebarDoubleClick
                onActivated: (v) => WindowManager.setTitlebarDoubleClick(v)
            }
        }
        SettingRow {
            label: qsTr("Minimize windows into application icon")
            Switch { checked: ShellSettings.dockMinimizeToApp; onToggled: (v) => ShellSettings.dockMinimizeToApp = v }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Automatically hide and show the Dock")
            Switch { checked: ShellSettings.dockAutohide; onToggled: (v) => ShellSettings.dockAutohide = v }
        }
        SettingRow {
            label: qsTr("Animate opening applications")
            Switch { checked: ShellSettings.dockLaunchAnimation; onToggled: (v) => ShellSettings.dockLaunchAnimation = v }
        }
        SettingRow {
            label: qsTr("Show indicators for open applications")
            Switch { checked: ShellSettings.dockIndicators; onToggled: (v) => ShellSettings.dockIndicators = v }
        }
        SettingRow {
            label: qsTr("Show suggested and recent apps in Dock")
            Switch { checked: ShellSettings.dockShowRecents; onToggled: (v) => ShellSettings.dockShowRecents = v }
        }
    }

    // Shelf: which service is the Music app (also asked by the Setup Assistant)
    SectionHeader { text: qsTr("Music") }
    Group {
        SettingRow {
            label: qsTr("Music service")
            detail: qsTr("Opens as Music from the Dock, Spotlight and the media keys. None takes Music out of the Dock; nothing is uninstalled.")
            PopupButton {
                objectName: "musicService"
                enabled: !MusicSetup.busy
                options: [{ value: "youtube", text: qsTr("YouTube Music") }, { value: "spotify", text: qsTr("Spotify") },
                          { value: "apple", text: qsTr("Apple Music") }, { value: "none", text: qsTr("None") }]
                    .filter((o) => o.value !== "apple" || MusicSetup.offersApple)
                value: MusicSetup.wanted !== "" ? MusicSetup.wanted : ShellSettings.musicService
                onActivated: (v) => MusicSetup.choose(v)
            }
        }
    }
    MusicInstall { setup: MusicSetup }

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
        SettingRow {
            label: qsTr("Show items")
            detail: qsTr("On Desktop")
            Switch { checked: ShellSettings.desktopItems; onToggled: (v) => ShellSettings.desktopItems = v }
        }
        SettingRow {
            alignTop: true
            label: qsTr("Click wallpaper to reveal desktop")
            detail: qsTr("Clicking your wallpaper will move all windows out of the way to allow access to your desktop items and widgets.")
            PopupButton {
                options: [{ value: "always", text: qsTr("Always") }, { value: "stage", text: qsTr("Only in Stage Manager") }]
                value: ShellSettings.clickWallpaperReveal
                onActivated: (v) => ShellSettings.clickWallpaperReveal = v
            }
        }
    }
    Group {
        TipRow {
            alignTop: true
            label: qsTr("Stage Manager")
            detail: qsTr("Stage Manager arranges your recent windows into a single strip for reduced clutter and quick access.")
            reason: qsTr("Shelf has no Stage Manager.")
            Switch { checked: false }
        }
    }

    // macOS Desktop & Dock > Mission Control and its Hot Corners… sheet
    SectionHeader { text: qsTr("Mission Control") }
    Group {
        SettingRow {
            alignTop: true
            label: qsTr("Displays have separate Spaces")
            detail: WindowManager.separateSpaces ? qsTr("Each display switches Spaces on its own.") : qsTr("All displays switch Spaces together.")
            Switch { checked: WindowManager.separateSpaces; onToggled: (v) => WindowManager.setSeparateSpaces(v) }
        }
    }
    FooterButtons {
        PushButton { objectName: "hotCorners"; text: qsTr("Hot Corners\u2026"); onClicked: hotCorners.open = true }
    }
    PaneSheet {
        id: hotCorners
        objectName: "hotCornersSheet"
        title: qsTr("Hot Corners")
        message: qsTr("Move the pointer into a corner of the screen to do this:")
        cancelText: ""                    // changes apply at once, like the rest of Settings
        onAccepted: open = false
        Group {
            Repeater {
                model: [{ key: "topLeft", text: qsTr("Top left") }, { key: "topRight", text: qsTr("Top right") },
                        { key: "bottomLeft", text: qsTr("Bottom left") }, { key: "bottomRight", text: qsTr("Bottom right") }]
                SettingRow {
                    id: cornerRow
                    required property var modelData
                    label: modelData.text
                    PopupButton {
                        options: [{ value: "", text: "—" }, { value: "mission-control", text: qsTr("Mission Control") },
                                  { value: "app-windows", text: qsTr("Application Windows") }, { value: "desktop", text: qsTr("Desktop") },
                                  { value: "notification-center", text: qsTr("Notification Center") }, { value: "apps", text: qsTr("Apps") },
                                  { value: "screen-saver", text: qsTr("Start Screen Saver") }, { value: "lock", text: qsTr("Lock Screen") }]
                        value: ShellSettings.hotCorners[cornerRow.modelData.key] || ""
                        onActivated: (v) => ShellSettings.setHotCorner(cornerRow.modelData.key, v)
                    }
                }
            }
        }
    }
}
