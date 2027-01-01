import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility > Zoom: KWin's zoom effect (loaded or unloaded live over D-Bus, remembered in kwinrc). Its shortcuts
// come from kglobalshortcutsrc.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    Group {
        SettingRow {
            label: qsTr("Use keyboard shortcuts to zoom")
            detail: qsTr("Zoom in with %1 and out with %2. While Zoom is on, these keys belong to it, not to apps.")
                    .arg(Accessibility.zoomInShortcut).arg(Accessibility.zoomOutShortcut)
            Switch { checked: Accessibility.zoomEnabled; onToggled: (v) => Accessibility.setZoomEnabled(v) }
        }
        SettingRow {
            label: qsTr("Use scroll gesture with modifier keys to zoom")
            Switch { objectName: "scrollZoom"; checked: Accessibility.scrollZoom !== ""; onToggled: (v) => Accessibility.setScrollZoom(v ? "ctrl" : "") }
        }
        SettingRow {
            visible: Accessibility.scrollZoom !== ""
            label: qsTr("Modifier key for scroll gesture")
            detail: Accessibility.scrollZoom === "ctrl" ? qsTr("Scrolling with Control held no longer reaches apps.") : ""
            PopupButton {
                options: [{ value: "ctrl", text: "\u2303 " + qsTr("Control") }, { value: "alt", text: "\u2325 " + qsTr("Option") }, { value: "meta", text: "\u2318 " + qsTr("Command") }]
                value: Accessibility.scrollZoom
                onActivated: (v) => Accessibility.setScrollZoom(v)
            }
        }
        TipRow {
            label: qsTr("Use trackpad gesture to zoom")
            reason: qsTr("Shelf can't zoom with a trackpad gesture yet.")
            Switch { checked: false }
        }
        SettingRow {
            label: qsTr("Hover Text")
            detail: qsTr("Press and hold \u2318 Command to show the text under the pointer large. Some apps don\u2019t say what stands there, and those that were open already may have to be opened again.")
            Switch { objectName: "hoverText"; checked: ShellSettings.hoverText; onToggled: (v) => ShellSettings.hoverText = v }
        }
        SettingRow {
            visible: ShellSettings.hoverText
            label: qsTr("Text size")
            PopupButton {
                objectName: "hoverTextSize"
                options: [24, 32, 48, 64, 96].map((n) => ({ value: n, text: qsTr("%1 pt").arg(n) }))
                value: ShellSettings.hoverTextSize
                text: qsTr("%1 pt").arg(ShellSettings.hoverTextSize)
                onActivated: (v) => ShellSettings.hoverTextSize = v
            }
        }
    }
}
