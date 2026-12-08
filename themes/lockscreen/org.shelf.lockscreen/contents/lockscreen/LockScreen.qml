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

    // the greeter's context property, read in root's scope: inside UnlockFlow `authenticator` names its own property
    readonly property var greeterAuthenticator: hasAuth ? authenticator : null
    UnlockFlow {
        id: unlock
        authenticator: root.greeterAuthenticator
    }

    function startAuthentication() { unlock.start() }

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
        onSubmitted: (pw) => unlock.submit(pw)
    }

    // any input focuses the pill; the screen itself keeps the account cluster visible
    MouseArea { anchors.fill: parent; z: -1; onPressed: root.reveal() }
    Keys.onPressed: (e) => { root.reveal(); e.accepted = false }
    focus: true
    // PAM starts on the first input, not when the greeter appears: at that point kscreenlocker's worker isn't ready,
    // startAuthenticating() is dropped ("Worker not ready yet") and the authenticator stays stuck in Authenticating,
    // so no later attempt could unlock (seen on a fresh VM install). Plasma's lock screen also waits for input.
    onViewVisibleChanged: if (viewVisible) forceActiveFocus()

    Connections {
        target: root.hasAuth ? authenticator : null
        function onFailed(kind) {
            if (kind !== 0) return   // noninteractive authenticators (fingerprint etc.)
            ui.message = ""
            ui.failed()
            unlock.failed()
        }
        function onSucceeded() { Qt.quit() }
        function onPromptForSecretChanged() {
            if (authenticator.promptForSecret === "") return
            ui.focusField()
            unlock.secretRequested()
        }
        function onErrorMessageChanged() { ui.message = authenticator.errorMessage }
        function onInfoMessageChanged() { ui.message = authenticator.infoMessage }
    }
}
