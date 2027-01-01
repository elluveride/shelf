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
        SettingRow {
            label: qsTr("Auto-play animated images")
            detail: ShellSettings.reduceMotion ? qsTr("Off while Reduce motion is on.")
                                               : qsTr("In Quick Look and Preview. Off: they show the first picture.")
            enabled: !ShellSettings.reduceMotion
            Switch {
                objectName: "autoPlayImages"
                checked: ShellSettings.autoPlayImages && !ShellSettings.reduceMotion
                onToggled: (v) => ShellSettings.autoPlayImages = v
            }
        }
    }
}
