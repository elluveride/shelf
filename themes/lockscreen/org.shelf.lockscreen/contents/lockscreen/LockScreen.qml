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

    Settings { id: appearance; category: "Appearance"; location: lockPreferences.location }
    property string chosenFont: ""   // read with the rest below: a binding can come before `location`

    function booleanPreference(key, fallback) {
        const value = lockPreferences.value(key, fallback)
        if (typeof value === "string")
            return value.toLowerCase() === "true" || value === "1"
        return value === true || value === 1
    }

    Component.onCompleted: {
        ui.largeClockVisible = booleanPreference("clockVisible", true)
        chosenFont = String(appearance.value("font", "") || "")
        ui.clockWeight = lockPreferences.value("clockWeight", "light")
        ui.showLockScreenMessage = booleanPreference("messageEnabled", false)
        ui.lockScreenMessage = lockPreferences.value("message", "")
    }

    // the greeter's context property, read in root's scope: inside UnlockFlow `authenticator` names its own property
    readonly property var greeterAuthenticator: hasAuth ? authenticator : null
    UnlockFlow {
        id: unlock
        authenticator: root.greeterAuthenticator
        onUnanswered: ui.failed(false)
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
        chosenFont: root.chosenFont
        queueTries: true
        onActivity: root.startAuthentication()
        onSubmitted: (pw) => unlock.submit(pw)
    }

    // Now Playing and notifications (LockFeed.qml). Fail-safe: it is loaded only once the password UI is on screen, a
    // file that doesn't load or throws leaves an empty Loader, and nothing below waits for it. Should it ever take the
    // whole greeter down, the greeter that kscreenlocker starts next counts its starts (guard.ini, cleared by
    // shelf-shell on unlock) and leaves the feed out before kscreenlocker gives up restarting it.
    property url feedSource: Qt.resolvedUrl("LockFeed.qml")
    readonly property string feedDirectory: StandardPaths.writableLocation(StandardPaths.RuntimeLocation) + "/shelf-lock"
    Settings { id: guard; category: "Lock"; location: root.feedDirectory + "/guard.ini" }
    function feedAllowed() {   // one start = one screen's view; two whole greeters may have shown it before
        try {
            const starts = Number(guard.value("starts", 0)) || 0
            guard.setValue("starts", starts + 1)
            guard.sync()
            return starts < 2 * Math.max(1, Qt.application.screens.length)
        } catch (e) {
            return false
        }
    }
    Loader {
        id: feedLoader
        objectName: "lockFeedLoader"
        anchors.fill: parent
        asynchronous: true
        focus: false
    }
    Connections {   // typed while Switch User had the keyboard: it belongs to the password
        target: feedLoader.item
        ignoreUnknownSignals: true
        function onTyped(text) { root.reveal(); ui.type(text) }
    }

    // ---- wallpaper screen saver (saver/LockSaver.qml): a picture over this screen, which is the real, running lock screen.
    // With the screen saver switched off nothing but that switch is read. Like the feed it comes after the password UI, through a Loader,
    // and nothing waits for it. Should it take the greeter down, kscreenlocker starts the next one with software rendering:
    // that one, and any other without the graphics card, shows the lock screen only.
    property url saverSource: Qt.resolvedUrl("saver/LockSaver.qml")
    Settings { id: saverPreferences; category: "ScreenSaver"; location: lockPreferences.location }
    Settings { id: saverRequest; category: "Saver"; location: root.feedDirectory + "/saver.ini" }
    function saverWanted(software, args) {
        try {
            if (software)
                return false
            // started by hand (hot corner, Spotlight): shelf-shell leaves the time and locks right after
            const asked = Number(saverRequest.value("start", 0)) || 0
            const byHand = asked > 0 && (Math.abs(Date.now() - asked) < 20000 || Number(guard.value("saverRequest", 0)) === asked)
            const enabled = saverPreferences.value("enabled", false)
            // after the idle time: every other lock (Lock Screen, sleep, a KWin that came back) says --immediateLock
            if (!byHand && ((enabled !== true && enabled !== "true") || args.indexOf("--immediateLock") >= 0))
                return false
            const starts = Number(guard.value("saverStarts", 0)) || 0
            guard.setValue("saverStarts", starts + 1)
            if (byHand)
                guard.setValue("saverRequest", asked)   // for a display that is plugged in later
            guard.sync()
            return starts < 4 * Math.max(1, Qt.application.screens.length)
        } catch (e) {
            return false
        }
    }
    function startSaver() {
        if (saverWanted(root.GraphicsInfo.api === GraphicsInfo.Software, Qt.application.arguments))
            saverLoader.source = root.saverSource
    }
    // the saver goes even when its own fade never ends
    // the key that ends it isn't typed (nor are its repeats), the next one is: the password field has the keyboard at once
    function endSaver(here) {
        if (!saverLoader.enabled)
            return
        saverGone.start()
        ui.ignoreHeldKey = here && saverLoader.item !== null && saverLoader.item.endedByKey === true
        saverLoader.enabled = false
        ui.focusField()
        if (here)
            root.reveal()
    }
    Timer { id: saverGone; interval: 600; onTriggered: saverLoader.active = false }
    Loader { id: saverLoader; objectName: "lockSaverLoader"; anchors.fill: parent; z: 1; onLoaded: if (item.over) root.endSaver(false) }
    Connections {
        target: saverLoader.item
        ignoreUnknownSignals: true
        function onEnding(here) { root.endSaver(here) }
    }
    Timer { interval: 0; running: root.viewVisible; onTriggered: root.startSaver() }

    Timer { interval: 0; running: root.viewVisible; onTriggered: if (root.feedAllowed()) feedLoader.setSource(root.feedSource, { directory: root.feedDirectory, chosenFont: root.chosenFont }) }

    // The password field has the keyboard from the start (LoginScreen.qml), so the first key is the first character. Other
    // keys and clicks elsewhere bring it back there.
    MouseArea { anchors.fill: parent; z: -1; onPressed: root.reveal() }
    Keys.onPressed: (e) => { root.reveal(); e.accepted = false }
    // PAM starts on the first input, not when the greeter appears: at that point kscreenlocker's worker isn't ready,
    // startAuthenticating() is dropped ("Worker not ready yet") and the authenticator stays stuck in Authenticating,
    // so no later attempt could unlock (seen on a fresh VM install). Plasma's lock screen also waits for input.
    onViewVisibleChanged: if (viewVisible) ui.focusField()

    Connections {
        target: root.hasAuth ? authenticator : null
        function onFailed(kind) {
            if (kind !== 0) return   // noninteractive authenticators (fingerprint etc.)
            ui.message = ""
            ui.failed(unlock.failed())
        }
        function onSucceeded() { Qt.quit() }
        function onPromptForSecretChanged() {
            if (authenticator.promptForSecret === "") return
            unlock.secretRequested()
            if (unlock.idle) ui.asked()
        }
        function onErrorMessageChanged() { ui.message = authenticator.errorMessage }
        function onInfoMessageChanged() { ui.message = authenticator.infoMessage }
    }
}
