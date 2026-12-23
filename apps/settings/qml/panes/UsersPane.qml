import QtQuick
import QtQuick.Dialogs
import QtQuick.Effects
import ShelfKit
import ShelfSettings

// Users & Groups (Golden Gate): the accounts from AccountsService (or /etc/passwd) with their role, and SDDM's automatic
// login. The info button of your own account changes its full name and picture. Adding users, groups or changing
// passwords needs an administrator (polkit) flow Shelf doesn't have yet, so those buttons are dimmed and say so.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Users.refresh()

    readonly property string adminReason: qsTr("Needs administrator rights through polkit, which Shelf's settings can't request yet. Use a terminal (useradd, passwd).")

    // a picture cut to a circle (`clip` only cuts to the rectangle)
    component Round: Item {
        id: round
        property alias source: img.source
        readonly property bool ready: img.status === Image.Ready
        Image {
            id: img
            anchors.fill: parent
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true; cache: false; visible: false
        }
        Rectangle { id: circle; anchors.fill: parent; radius: width / 2; visible: false; layer.enabled: true }
        MultiEffect { anchors.fill: parent; source: img; maskEnabled: true; maskSource: circle; visible: round.ready }
    }

    PaneSheet {
        id: edit
        property string login
        property string before
        property url picture: ""   // chosen here, saved with Done
        function start(user) {
            login = user.login; before = user.name === user.login ? "" : user.name
            nameField.text = before; picture = ""; open = true
            nameField.focusInput()
        }
        readonly property string nameProblem: nameField.text.trim() === before ? "" : Users.nameProblem(nameField.text)
        title: qsTr("Edit \u201c%1\u201d").arg(login)
        message: qsTr("The name and picture appear on the login screen and in System Settings. The account name stays.")
        acceptEnabled: nameProblem === ""
        onAccepted: {
            if (nameField.text.trim() !== before) Users.setRealName(nameField.text)
            if (picture.toString() !== "") Users.setPicture(picture)
            open = false
        }
        SheetField { id: nameField; objectName: "fullName"; inputName: "fullNameInput"; label: qsTr("Full name:"); onAccepted: if (edit.acceptEnabled) edit.accepted() }
        Text {
            visible: text !== "" && nameField.text !== ""
            width: parent.width; wrapMode: Text.WordWrap
            text: edit.nameProblem; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
        }
        Flickable {
            width: parent.width
            height: Math.min(contentHeight, Tokens.settingsUserPictures)
            contentHeight: flow.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Flow {
                id: flow
                x: Tokens.settingsUserPictureGap / 2; width: parent.width - 2 * x
                topPadding: x; bottomPadding: x
                spacing: Tokens.settingsUserPictureGap
                Repeater {
                    model: edit.open ? Users.pictures() : []
                    Item {
                        id: pic
                        required property var modelData
                        objectName: "picture-" + modelData.name
                        width: Tokens.settingsUserPicture; height: width
                        Rectangle {
                            visible: edit.picture.toString() === pic.modelData.url.toString()
                            anchors { fill: parent; margins: -Tokens.settingsUserPictureGap / 3 }
                            radius: width / 2; color: "transparent"; border.width: 2; border.color: Tokens.accent
                        }
                        Round { anchors.fill: parent; source: pic.modelData.url }
                        TapHandler { onTapped: edit.picture = pic.modelData.url }
                    }
                }
            }
        }
        Row {
            spacing: Tokens.settingsTrailSpacing
            PushButton { text: qsTr("Choose File\u2026"); onClicked: dialog.open() }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: edit.picture.toString() === "" ? "" : decodeURIComponent(edit.picture.toString().split("/").pop())
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
            }
        }
    }
    FileDialog {
        id: dialog
        title: qsTr("Choose a Picture")
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp)")]
        onAccepted: edit.picture = selectedFile
    }

    Text {
        visible: Users.problem !== ""
        x: Tokens.settingsGroupPadding; width: parent.width - 2 * x; wrapMode: Text.WordWrap
        text: Users.problem; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
    }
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
                    Round {
                        id: face
                        anchors.fill: parent
                        source: userRow.modelData.icon ? userRow.modelData.icon + "?r=" + Users.revision : ""
                    }
                    SFSymbol {
                        anchors.centerIn: parent
                        visible: !face.ready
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
                Item {   // your own account
                    objectName: "editUser"
                    visible: userRow.modelData.current && Users.canEdit
                    anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    width: Tokens.settingsInfoButton; height: width
                    SFSymbol { anchors.centerIn: parent; name: "info.circle"; pointSize: 13; color: Tokens.labelSecondary }
                    TapHandler { onTapped: edit.start(userRow.modelData) }
                }
                Tip {
                    visible: !(userRow.modelData.current && Users.canEdit)
                    anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    reason: userRow.modelData.current ? qsTr("The accounts service (AccountsService) isn\u2019t running, so the account can\u2019t be changed.")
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
