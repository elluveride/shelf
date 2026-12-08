import QtQuick
import QtCore

// Shelf lock screen (IDEA.md 5.9), loaded by kscreenlocker_greet from the Plasma/Shell package named by
// PLASMA_DEFAULT_SHELL (startshelf sets it). Context from the greeter: authenticator (PamAuthenticators),
// kscreenlocker_userName, kscreenlocker_userImage. Any QML error here makes kscreenlocker fall back to its
// built-in locker, so a broken theme can't lock the owner out.
// The avatar, name and password hint stay visible while idle; hovering or typing reveals the field.
Item {
    id: root
    // magic properties/signals kscreenlocker looks for
    property bool viewVisible: false
    property bool suspendToRamSupported: false
    property bool suspendToDiskSupported: false
    property bool debug: false
    property string notification
    signal suspendToDisk()
    signal suspendToRam()
    signal clearPassword()
    signal notificationRepeated()
    implicitWidth: 800
    implicitHeight: 600

    readonly property bool hasAuth: typeof authenticator !== "undefined" && authenticator !== null
    readonly property string userName: typeof kscreenlocker_userName !== "undefined" ? kscreenlocker_userName : ""
    readonly property string userImage: typeof kscreenlocker_userImage !== "undefined" ? kscreenlocker_userImage : ""
    property bool authStarted: false

    Settings {
        id: lockPreferences
        category: "LockScreen"
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/shelf/shell.conf"
    }

    function booleanPreference(key, fallback) {
        const value = lockPreferences.value(key, fallback)
        if (typeof value === "string")
            return value.toLowerCase() === "true" || value === "1"
        return value === true || value === 1
    }

    Component.onCompleted: {
        ui.largeClockVisible = booleanPreference("clockVisible", true)
        ui.clockWeight = lockPreferences.value("clockWeight", "light")
        ui.showLockScreenMessage = booleanPreference("messageEnabled", false)
        ui.lockScreenMessage = lockPreferences.value("message", "")
    }

    function startAuthentication() {
        if (!authStarted && hasAuth) {
            authStarted = true
            authenticator.startAuthenticating()
        }
    }

    function reveal() {
        if (!ui.revealed)
            ui.revealed = true
        startAuthentication()
        ui.focusField()
    }

    LoginScreen {
        id: ui
        objectName: "lockLoginUi"
        anchors.fill: parent
        // shelf-shell keeps this symlink pointing at the current wallpaper
        wallpaper: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
        users: [{ name: root.userName, realName: root.userName, icon: root.userImage }]
        revealed: true
        busy: root.hasAuth && authenticator.busy
        onSubmitted: (pw) => { if (root.hasAuth) authenticator.respond(pw) }
    }

    // any input focuses the pill; the screen itself keeps the account cluster visible
    MouseArea { anchors.fill: parent; z: -1; onPressed: root.reveal() }
    Keys.onPressed: (e) => { root.reveal(); e.accepted = false }
    focus: true
    onViewVisibleChanged: if (viewVisible) { forceActiveFocus(); startAuthentication() }
    onHasAuthChanged: if (viewVisible) startAuthentication()

    Connections {
        target: root.hasAuth ? authenticator : null
        function onFailed(kind) {
            if (kind !== 0) return   // noninteractive authenticators (fingerprint etc.)
            ui.message = ""
            ui.failed()
        }
        function onSucceeded() { Qt.quit() }
        function onPromptForSecretChanged() { ui.focusField() }
        function onErrorMessageChanged() { ui.message = authenticator.errorMessage }
        function onInfoMessageChanged() { ui.message = authenticator.infoMessage }
    }
}
