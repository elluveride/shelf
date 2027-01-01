import QtQuick
import ShelfKit
import ShelfSettings

// General > Software Update: newer Arch packages and Flatpak apps. Checked when the pane opens; Update Now runs pacman
// in Terminal, where the password is typed. When KWin or Qt is among them (or the list may be old), it runs shelf-update
// instead, which rebuilds Shelf afterwards: KWin refuses effects built for another version.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    readonly property int count: SoftwareUpdate.packages.length + SoftwareUpdate.flatpaks.length
    property bool details: false
    Component.onCompleted: if (!SoftwareUpdate.checked) SoftwareUpdate.check()
    component Note: Text {
        x: Tokens.settingsGroupPadding
        width: parent ? parent.width - 2 * x : 0
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }

    Group {
        SettingRow {
            header: true; icon: "arrow.clockwise"; iconColor: "grey"
            label: SoftwareUpdate.checking ? qsTr("Checking for updates…")
                 : pane.count > 0 ? (pane.count === 1 ? qsTr("1 update is available") : qsTr("%1 updates are available").arg(pane.count))
                 : SoftwareUpdate.problem !== "" ? qsTr("Updates couldn\u2019t be checked") : qsTr("Your system is up to date")
            detail: SoftwareUpdate.problem
            PushButton { text: qsTr("Check Now"); enabled: !SoftwareUpdate.checking; onClicked: SoftwareUpdate.check() }
        }
        SettingRow {
            visible: SoftwareUpdate.packages.length > 0
            label: qsTr("Arch packages"); detail: qsTr("%1 to update, in Terminal").arg(SoftwareUpdate.packages.length)
            PushButton { text: pane.details ? qsTr("Hide Details") : qsTr("Details…"); onClicked: pane.details = !pane.details }
            PushButton { text: qsTr("Update Now"); primary: true; objectName: "updateNow"
                onClicked: SoftwareUpdate.rebuildFor !== "" ? warning.open = true : SoftwareUpdate.install(!SoftwareUpdate.fresh) }
        }
        SettingRow {
            visible: SoftwareUpdate.rebuildFor !== ""
            label: qsTr("Shelf needs a rebuild"); detail: qsTr("The updates bring %1. Shelf\u2019s glass, title bars and Mission Control are built for the version you have.").arg(SoftwareUpdate.rebuildFor)
        }
        Repeater {
            model: pane.details ? SoftwareUpdate.packages : []
            SettingRow {
                id: pkg
                required property var modelData
                label: modelData.name; indent: 1
                Text { text: pkg.modelData.from + " \u2192 " + pkg.modelData.to; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
            }
        }
        Repeater {
            model: SoftwareUpdate.flatpaks
            SettingRow {
                id: app
                required property var modelData
                label: modelData.name; detail: qsTr("Update it in the App Store")
                Text { text: app.modelData.to; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary }
            }
        }
    }
    PaneSheet {
        id: warning
        title: qsTr("Update and rebuild Shelf?")
        message: qsTr("These updates bring %1. Until Shelf is rebuilt for it, windows have no glass and plain title bars. Terminal installs the updates, rebuilds Shelf from its source folder and asks for your password. This can take a while; log out when it is done.").arg(SoftwareUpdate.rebuildFor)
        acceptText: qsTr("Update and Rebuild")
        onAccepted: { open = false; SoftwareUpdate.install(true) }
    }
    Note { text: qsTr("Packages from the AUR aren\u2019t part of this. Update them in the App Store, where you can read what changed.") }
    Note {
        visible: !SoftwareUpdate.fresh
        text: qsTr("Without the pacman-contrib package this only shows what was new at the last update of the package lists. Update Now then also checks whether Shelf needs a rebuild.")
    }
}
