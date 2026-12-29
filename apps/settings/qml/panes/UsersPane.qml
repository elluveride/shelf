import QtQuick
import QtQuick.Dialogs
import QtQuick.Effects
import ShelfKit
import ShelfSettings

// Users & Groups (Golden Gate): the accounts from AccountsService (or /etc/passwd) with their role, and SDDM's automatic
// login. The info button opens an account: your own full name and picture, anybody's password, account type, deleting. What
// polkit has to allow brings up Shelf's password dialog; the sheet waits for it. What must never happen (deleting or demoting
// the last administrator, yourself, or whoever is logged in) is refused by Users itself and dimmed here with the reason.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Users.refresh()

    readonly property string noService: qsTr("The accounts service (AccountsService) isn\u2019t running, so accounts can\u2019t be changed.")
    readonly property int passwordLength: 4   // macOS' own minimum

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

    // a sheet that sends a change: it waits for the answer, closes when it was done and says why it wasn't
    component ChangeSheet: PaneSheet {
        id: change
        property bool waiting: false
        default property alias fields: slot.data
        function send(run) { waiting = true; run() }
        onOpenChanged: if (open) Users.clearProblem(); else waiting = false
        onCanceled: waiting = false
        Connections {
            target: Users
            enabled: change.waiting
            function onFinished(ok, partly) { change.waiting = false; change.done(ok || partly) }
        }
        function done(ok) { if (ok) open = false }
        Column { id: slot; width: parent.width; spacing: Tokens.settingsWifiFieldGap }
        Text {
            objectName: "changeStatus"
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
            visible: text !== ""
            width: parent.width; wrapMode: Text.WordWrap
            text: change.waiting ? qsTr("Waiting for an administrator\u2019s password\u2026") : Users.problem
            font: Tokens.subheadlineStyleFont
            color: change.waiting || Users.problem === "" ? Tokens.labelSecondary : Tokens.portalDialogError
        }
    }
    component Hint: Text {
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        visible: text !== ""
        width: parent ? parent.width : 0; wrapMode: Text.WordWrap
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
    }
    // "" = both fields hold the same, long enough password
    function passwordProblem(first, second) {
        return first.length === 0 ? "" : first.length < passwordLength ? qsTr("Use at least %1 characters.").arg(passwordLength)
             : second.length > 0 && (second.input.revision < 0 || first.input.revision < 0 || !first.input.matches(second.input)) ? qsTr("The passwords don\u2019t match.") : ""
    }
    function passwordReady(first, second) { return first.length >= passwordLength && second.length > 0 && passwordProblem(first, second) === "" }

    ChangeSheet {
        id: add
        objectName: "addSheet"
        property bool admin: false
        property bool ownLogin: false   // typed by hand: no longer made from the full name
        function start() {
            admin = false; ownLogin = false
            newName.text = ""; newLogin.text = ""; first.clear(); second.clear()
            open = true
            newName.focusInput()
        }
        readonly property string loginProblem: open && newLogin.text !== "" ? Users.loginProblem(newLogin.text) : ""
        readonly property string nameProblem: newName.text.trim() !== "" ? Users.nameProblem(newName.text) : ""
        title: qsTr("Add a New User")
        message: qsTr("A standard user can\u2019t change this computer\u2019s settings or other users. An administrator can change everything.")
        acceptText: qsTr("Create User")
        acceptEnabled: !Users.busy && newLogin.text !== "" && loginProblem === "" && nameProblem === "" && pane.passwordReady(first, second)
        onAccepted: send(() => Users.addUser(newName.text, newLogin.text, admin, first.input))   // wipes it
        onOpenChanged: if (!open) { first.clear(); second.clear() }
        function done(ok) { second.clear(); if (ok) open = false; else first.focusInput() }
        Row {
            spacing: Tokens.settingsWifiLabelGap
            Text { width: Tokens.settingsWifiLabelWidth; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter
                   text: qsTr("New account:"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
            PopupButton {
                objectName: "accountType"
                enabled: !Users.busy
                value: add.admin
                options: [{ value: false, text: qsTr("Standard") }, { value: true, text: qsTr("Administrator") }]
                onActivated: (v) => add.admin = v
            }
        }
        SheetField { id: newName; inputName: "newName"; enabled: !Users.busy; label: qsTr("Full name:"); onTextChanged: if (!add.ownLogin) newLogin.text = Users.suggestedLogin(text) }
        SheetField {
            id: newLogin
            inputName: "newLogin"; enabled: !Users.busy
            label: qsTr("Account name:")
            onTextChanged: if (text !== Users.suggestedLogin(newName.text)) add.ownLogin = text !== ""
        }
        SecretField { id: first; inputName: "newPassword"; enabled: !Users.busy; label: qsTr("Password:") }
        SecretField { id: second; inputName: "newPasswordAgain"; enabled: !Users.busy; label: qsTr("Verify:") }
        Hint { objectName: "addProblem"; text: add.nameProblem || add.loginProblem || pane.passwordProblem(first, second) }
        Hint { visible: newLogin.text !== "" && add.loginProblem === ""; text: qsTr("The home folder will be /home/%1. The account name can\u2019t be changed later.").arg(newLogin.text) }
    }

    ChangeSheet {
        id: password
        objectName: "passwordSheet"
        property string login
        property string name
        property bool own: false
        function start(user) {
            login = user.login; name = user.name; own = user.current
            newFirst.clear(); newSecond.clear()
            open = true
            newFirst.focusInput()
        }
        title: own ? qsTr("Change Your Password") : qsTr("Change the Password of \u201c%1\u201d").arg(name)
        message: own ? qsTr("You use this password to log in, to unlock the screen and to allow changes. The wallet with your saved passwords (KWallet) keeps the old one until you change it there.")
                     : qsTr("The user logs in with the new password from now on. Their wallet of saved passwords (KWallet) keeps the old one.")
        acceptText: qsTr("Change Password")
        acceptEnabled: !Users.busy && pane.passwordReady(newFirst, newSecond)
        onAccepted: send(() => Users.setPassword(login, newFirst.input))   // wipes it
        onOpenChanged: if (!open) { newFirst.clear(); newSecond.clear() }
        function done(ok) { newSecond.clear(); if (ok) open = false; else newFirst.focusInput() }
        SecretField { id: newFirst; inputName: "changedPassword"; enabled: !Users.busy; label: qsTr("New password:") }
        SecretField { id: newSecond; inputName: "changedPasswordAgain"; enabled: !Users.busy; label: qsTr("Verify:") }
        Hint { objectName: "passwordProblem"; text: pane.passwordProblem(newFirst, newSecond) }
    }

    ChangeSheet {
        id: remove
        alert: true
        objectName: "deleteSheet"
        property var user: ({})
        property bool files: false
        function start(u) { user = u; files = false; open = true }
        title: qsTr("Are you sure you want to delete the user account \u201c%1\u201d?").arg(user.name || "")
        message: qsTr("Choose what happens to the home folder of this account.")
        acceptText: files ? qsTr("Delete User and Files") : qsTr("Delete User")
        destructive: true   // Return is Cancel
        acceptEnabled: !Users.busy
        onAccepted: send(() => Users.deleteUser(user.login, files))
        RadioRow {
            objectName: "keepHome"
            enabled: !Users.busy
            checked: !remove.files
            label: qsTr("Don\u2019t change the home folder")
            detail: qsTr("The files stay in %1.").arg(remove.user.home || "")
            onChosen: remove.files = false
        }
        RadioRow {
            objectName: "deleteHome"
            enabled: !Users.busy && !remove.user.homeRefusal
            checked: remove.files
            label: qsTr("Delete the home folder")
            detail: remove.user.homeRefusal || qsTr("Everything in %1 is erased for good. It doesn\u2019t go to the Trash.").arg(remove.user.home || "")
            onChosen: remove.files = true
        }
    }

    PaneSheet {
        id: edit
        objectName: "editSheet"
        property string login
        property string before
        property url picture: ""   // chosen here, saved with Done
        // looked up by name: the list is made anew with every change
        readonly property var user: Users.users.find((u) => u.login === login) || ({})
        readonly property bool own: !!user.current
        function start(user) {
            login = user.login; before = user.name === user.login ? "" : user.name
            nameField.text = before; picture = ""; open = true
            Users.clearProblem()
            if (user.current) nameField.focusInput()
        }
        readonly property string nameProblem: nameField.text.trim() === before ? "" : Users.nameProblem(nameField.text)
        title: own ? qsTr("Edit \u201c%1\u201d").arg(login) : user.name || login
        message: own ? qsTr("The name and picture appear on the login screen and in System Settings. The account name stays.")
                     : qsTr("Account name: %1. Home folder: %2.").arg(login).arg(user.home || "")
        cancelText: own ? qsTr("Cancel") : ""
        acceptEnabled: nameProblem === ""
        onAccepted: {
            if (!own) { open = false; return }
            if (nameField.text.trim() !== before) Users.setRealName(nameField.text)
            if (picture.toString() !== "") Users.setPicture(picture)
            open = false
        }
        SheetField { id: nameField; visible: edit.own; objectName: "fullName"; inputName: "fullNameInput"; label: qsTr("Full name:"); onAccepted: if (edit.acceptEnabled) edit.accepted() }
        Text {
            visible: edit.own && text !== "" && nameField.text !== ""
            width: parent.width; wrapMode: Text.WordWrap
            text: edit.nameProblem; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
        }
        Flickable {
            id: scrolled
            Scroller { of: scrolled }
            visible: edit.own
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
                    model: edit.open && edit.own ? Users.pictures() : []
                    Item {
                        id: pic
                        required property var modelData
                        objectName: "picture-" + modelData.name
                        width: Tokens.settingsUserPicture; height: width
                        activeFocusOnTab: true
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: qsTr("Picture %1").arg(modelData.name)
                        Accessible.checkable: true
                        Accessible.checked: edit.picture.toString() === modelData.url.toString()
                        Accessible.focusable: true
                        Accessible.onPressAction: edit.picture = modelData.url
                        Keys.onSpacePressed: edit.picture = modelData.url
                        FocusRing { target: pic }
                        Rectangle {
                            visible: edit.picture.toString() === pic.modelData.url.toString()
                            anchors { fill: parent; margins: -Tokens.settingsUserPictureGap / 3 }
                            radius: width / 2; color: "transparent"; border.width: 2; border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
                        }
                        Round { anchors.fill: parent; source: pic.modelData.url }
                        TapHandler { onTapped: edit.picture = pic.modelData.url }
                    }
                }
            }
        }
        Row {
            visible: edit.own
            spacing: Tokens.settingsTrailSpacing
            PushButton { text: qsTr("Choose File\u2026"); onClicked: dialog.open() }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, parent.parent.width * 0.6)
                elide: Text.ElideMiddle
                text: edit.picture.toString() === "" ? "" : decodeURIComponent(edit.picture.toString().split("/").pop())
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
            }
        }
        Group {
            SettingRow {
                label: qsTr("Password")
                detail: edit.user.noPassword ? qsTr("None yet, or the account is locked: nobody can log in to it.") : ""
                PushButton { objectName: "changePassword"; enabled: !Users.busy; text: qsTr("Change\u2026"); onClicked: { edit.open = false; password.start(edit.user) } }
            }
            SettingRow {
                id: adminRow
                readonly property bool admin: !!edit.user.admin
                readonly property string refusal: admin ? edit.user.demoteRefusal || "" : ""
                label: qsTr("Allow this user to administer this computer")
                detail: refusal
                Switch {
                    objectName: "adminSwitch"
                    enabled: !Users.busy && adminRow.refusal === ""
                    checked: adminRow.admin
                    onToggled: (v) => Users.setAdmin(edit.login, v)
                }
            }
            SettingRow {
                label: qsTr("Delete this account")
                detail: edit.user.deleteRefusal || ""
                PushButton {
                    objectName: "deleteUser"
                    destructive: true
                    enabled: !Users.busy && !edit.user.deleteRefusal
                    text: qsTr("Delete User\u2026")
                    onClicked: { edit.open = false; remove.start(edit.user) }
                }
            }
        }
        Hint { objectName: "editStatus"; text: Users.busy ? qsTr("Waiting for an administrator\u2019s password\u2026") : Users.problem }
    }
    FileDialog {
        id: dialog
        title: qsTr("Choose a Picture")
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.tif *.tiff *.bmp)")]
        onAccepted: edit.picture = selectedFile
    }

    Text {
        visible: Users.problem !== "" && !add.open && !password.open && !remove.open && !edit.open   // a sheet says it itself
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
                    anchors { left: avatar.right; leftMargin: Tokens.settingsGroupPadding; right: info.left; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Text { width: parent.width; elide: Text.ElideRight; horizontalAlignment: Text.AlignLeft; text: userRow.modelData.name; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: (userRow.modelData.admin ? qsTr("Admin") : qsTr("Standard"))
                              + (userRow.modelData.loggedIn && !userRow.modelData.current ? "  \u00b7  " + qsTr("Logged in") : "")
                              + (userRow.modelData.noPassword ? "  \u00b7  " + qsTr("No password") : "")
                              + (userRow.modelData.name !== userRow.modelData.login ? "  \u00b7  " + userRow.modelData.login : "")
                        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
                    }
                }
                Item {
                    id: info
                    activeFocusOnTab: true
                    Keys.onSpacePressed: edit.start(userRow.modelData)
                    Accessible.focusable: true
                    FocusRing { target: info }
                    objectName: userRow.modelData.current ? "editUser" : "editUser-" + userRow.modelData.login
                    visible: Users.canManage
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Info about %1").arg(userRow.modelData.name)
                    Accessible.onPressAction: edit.start(userRow.modelData)
                    anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    width: Tokens.settingsInfoButton; height: width
                    SFSymbol { anchors.centerIn: parent; name: "info.circle"; pointSize: 13; color: Tokens.labelSecondary }
                    TapHandler { onTapped: edit.start(userRow.modelData) }
                }
                Tip {
                    visible: !Users.canManage
                    anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                    reason: pane.noService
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
        Tip { reason: qsTr("Groups of users aren\u2019t something the accounts service knows. In Terminal: sudo groupadd NAME, then sudo gpasswd -a USER NAME."); PushButton { text: qsTr("Add Group\u2026") } }
        PushButton { objectName: "addUser"; visible: Users.canManage; enabled: !Users.busy; text: qsTr("Add User\u2026"); onClicked: add.start() }
        Tip { visible: !Users.canManage; reason: pane.noService; PushButton { text: qsTr("Add User\u2026") } }
    }
    Group {
        TipRow {
            label: qsTr("Automatically log in as")
            detail: Users.autoLoginUser === "" ? qsTr("The login screen asks for a password.")
                                               : qsTr("Anyone who turns this computer on is logged in without a password.")
            // AccountsService's SetAutomaticLogin writes GDM's or LightDM's file and says it worked; SDDM reads neither
            reason: qsTr("Shelf doesn\u2019t switch this: the accounts service can\u2019t set it for this login screen (SDDM). It is User= under [Autologin] in /etc/sddm.conf.d, for an administrator to edit.")
            PopupButton { value: Users.autoLoginUser === "" ? qsTr("Off") : Users.autoLoginUser }
        }
    }
}
