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
        TipRow {
            label: qsTr("Use trackpad gesture to zoom")
            reason: qsTr("Shelf can't zoom with a trackpad gesture yet.")
            Switch { checked: false }
        }
        TipRow {
            label: qsTr("Hover Text")
            reason: qsTr("Hover Text needs the screen reader layer Shelf doesn't have yet.")
            Switch { checked: false }
        }
    }
}
