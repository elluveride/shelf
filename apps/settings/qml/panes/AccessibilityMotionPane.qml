import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility > Motion. Reduce motion swaps Shelf's zooms and springs for short cross-fades (Tokens.reduceMotion)
// and sets KDE's animation speed to instant (kdeglobals AnimationDurationFactor = 0: KWin window effects, KDE apps).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    Group {
        SettingRow {
            label: qsTr("Reduce motion")
            detail: qsTr("Reduce the motion of the user interface, including the Dock, Control Center, menus and window animations.")
            Switch {
                checked: ShellSettings.reduceMotion
                onToggled: (v) => { ShellSettings.reduceMotion = v; Accessibility.setKdeReduceMotion(v) }
            }
        }
        TipRow {
            label: qsTr("Auto-play animated images")
            reason: qsTr("Shelf's apps don't play animated images, so there is nothing to pause yet.")
            Switch { checked: true }
        }
    }
}
