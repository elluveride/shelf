import QtQuick
import ShelfKit
import ShelfSettings

// General > Storage: the root volume and home (QStorageInfo), read-only.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap
    readonly property var disk: SystemInfo.storage("/")

    Group {
        Column {
            width: parent.width; padding: Tokens.settingsGroupPadding; spacing: 10
            Item {
                width: parent.width - 2 * parent.padding; height: name.height
                Text { id: name; text: pane.disk.name || qsTr("System"); font: Tokens.emphasizedFont; color: Tokens.labelPrimary }
                Text {
                    anchors.right: parent.right
                    text: qsTr("%1 of %2 used").arg(pane.disk.used).arg(pane.disk.total)
                    font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
            }
            Rectangle {
                width: parent.width - 2 * parent.padding; height: 22; radius: 5
                color: Tokens.settingsControl
                Rectangle { width: parent.width * (pane.disk.fraction || 0); height: parent.height; radius: 5; color: Tokens.accent }
            }
            Text {
                text: qsTr("%1 available").arg(pane.disk.available)
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
            }
        }
    }
    Group {
        SettingRow { label: qsTr("Device"); Text { text: pane.disk.device || ""; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
        SettingRow { label: qsTr("File system"); Text { text: pane.disk.fileSystem || ""; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
    }
}
