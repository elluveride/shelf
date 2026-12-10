import QtQuick
import ShelfKit
import ShelfSettings

// Users & Groups (Golden Gate), read-only: the accounts from AccountsService (or /etc/passwd) with their role, and
// SDDM's automatic login. Adding users, groups or changing passwords needs an administrator (polkit) flow Shelf
// doesn't have yet, so those buttons are dimmed and say so.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Users.refresh()

    readonly property string adminReason: qsTr("Needs administrator rights through polkit, which Shelf's settings can't request yet. Use a terminal (useradd, passwd).")

    Group {
        Repeater {
            model: Users.users
            Item {
                id: userRow
                required property var modelData
                property bool topSeparator: false   // set by Group
                width: parent ? parent.width : 0
                height: Tokens.settingsLinkRowHeight + 6
                Rectangle {
                    visible: userRow.topSeparator
                    x: Tokens.settingsGroupPadding; width: parent.width - 2 * x; height: 1
                    color: Tokens.separator
                }
                Rectangle {
                    id: avatar
                    x: Tokens.settingsGroupPadding
                    anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.settingsUserAvatar; height: width; radius: width / 2
                    color: Tokens.settingsControl
                    clip: true
                    Image {
                        id: face
                        anchors.fill: parent
                        visible: status === Image.Ready
                        source: userRow.modelData.icon || ""
                        sourceSize: Qt.size(2 * Tokens.settingsUserAvatar, 2 * Tokens.settingsUserAvatar)
                        fillMode: Image.PreserveAspectCrop
                    }
                    SFSymbol {
                        anchors.centerIn: parent
                        visible: !face.visible
                        name: "person.fill"; pointSize: Math.round(Tokens.settingsUserAvatar * 0.5); color: Tokens.labelSecondary
                    }
                }
                Column {
                    anchors { left: avatar.right; leftMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Text { text: userRow.modelData.name; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    Text {
                        text: (userRow.modelData.admin ? qsTr("Admin") : qsTr("Standard"))
                              + (userRow.modelData.name !== userRow.modelData.login ? "  \u00b7  " + userRow.modelData.login : "")
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
                Tip {
                    anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    reason: userRow.modelData.current ? pane.adminReason
                          : qsTr("Editing another account needs administrator rights.")
                    Item {
                        width: Tokens.settingsInfoButton; height: Tokens.settingsInfoButton
                        SFSymbol { anchors.centerIn: parent; name: "info.circle"; pointSize: 13; color: Tokens.labelSecondary }
                    }
                }
            }
        }
    }
    Row {
        anchors.right: parent.right
        spacing: 8
        Tip { reason: pane.adminReason; PushButton { text: qsTr("Change Password…") } }
        Tip { reason: pane.adminReason; PushButton { text: qsTr("Add Group…") } }
        Tip { reason: pane.adminReason; PushButton { text: qsTr("Add User…") } }
    }
    Group {
        TipRow {
            label: qsTr("Automatically log in as")
            detail: Users.autoLoginUser === "" ? qsTr("Set by the login screen (SDDM) configuration.")
                                               : qsTr("The login screen signs in without a password.")
            reason: qsTr("Automatic login is set in /etc/sddm.conf.d, which needs administrator rights to change.")
            PopupButton { value: Users.autoLoginUser === "" ? qsTr("Off") : Users.autoLoginUser }
        }
    }
}
