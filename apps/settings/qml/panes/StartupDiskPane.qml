import QtQuick
import ShelfKit
import ShelfSettings

// General > Startup Disk: the systems the firmware can start (UEFI boot entries), read-only. Choosing another one writes
// firmware variables as root; the boot menu does the same without that.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Sharing.readBootEntries()
    component Note: Text {
        x: Tokens.settingsGroupPadding
        width: parent ? parent.width - 2 * x : 0
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }

    SectionHeader { first: true; text: qsTr("Startup systems") }
    Group {
        SettingRow { visible: Sharing.bootEntries.length === 0; label: qsTr("No boot entries can be read"); enabled: false }
        Repeater {
            model: Sharing.bootEntries
            SettingRow {
                id: entry
                required property var modelData
                label: modelData.name; icon: "internaldrive"
                Text { visible: entry.modelData.current; text: qsTr("Started from"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
    Note { text: qsTr("To start another system, restart and pick it in the boot menu.") }
}
