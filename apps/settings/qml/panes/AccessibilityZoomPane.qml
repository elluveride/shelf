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
        TipRow {
            label: qsTr("Hover Text")
            reason: qsTr("Shelf can\u2019t enlarge only the text under the pointer. Zoom enlarges the whole screen.")
            Switch { checked: false }
        }
    }
}
