import QtQuick
import QtQuick.Window
import QtQml

// Shelf login (SDDM, Theme-API 2, Qt 6). The layout lives in LoginScreen.qml (shared with the lock screen).
// SDDM creates one view per screen; only the primary one takes input, the others show wallpaper + clock.
Item {
    id: main
    width: 1440
    height: 900
    // The first display. SDDM's own `primaryScreen` is set once per view and never again: with that monitor unplugged or
    // switched off, no other one would offer a password field. All views look at the same list, so it is always exactly one.
    readonly property var displays: Application.screens
    // Where the X server mirrors them, the views lie on top of each other, the last one uppermost: that one, or the field is hidden.
    readonly property string primaryName: {
        let p = displays.length ? displays[0] : null
        for (let i = 1; i < displays.length; ++i)
            if (displays[i].virtualX === p.virtualX && displays[i].virtualY === p.virtualY) p = displays[i]
        return p ? p.name : ""
    }
    readonly property bool primary: displays.length < 2 || Screen.name === primaryName
    onPrimaryChanged: if (primary) ui.focusField()
    property var users: []
    property int current: Math.max(0, userModel.lastIndex)
    // Nobody has signed in here yet: Shelf. SDDM would take the first by name, and that is Plasma, which is black without plasma-desktop
    property int sessionIndex: userModel.lastUser === "" && shelfSession >= 0 ? shelfSession : Math.max(0, sessionModel.lastIndex)
    property int shelfSession: -1
    Instantiator {
        model: sessionModel
        delegate: QtObject {
            required property string file
            required property int index
            Component.onCompleted: if (file.endsWith("/shelf.desktop")) main.shelfSession = index
        }
    }

    Instantiator {   // userModel -> plain array for LoginScreen
        id: inst
        model: userModel
        delegate: QtObject {
            required property string name
            required property string realName
            required property string icon
            required property bool needsPassword
        }
        onObjectAdded: main.collect()
        onObjectRemoved: main.collect()
    }
    Instantiator {
        id: desktops
        model: sessionModel
        delegate: QtObject { required property string name }
        onObjectAdded: main.collectSessions()
        onObjectRemoved: main.collectSessions()
    }
    property var sessions: []
    function collectSessions() {
        const out = []
        for (let i = 0; i < desktops.count; ++i) {
            const s = desktops.objectAt(i)
            if (s) out.push(s.name)
        }
        sessions = out
    }
    // The last start of Shelf ended without a desktop. startshelf makes the next one simpler by itself, in the end Safe Mode.
    Loader { id: failedStarts; source: "FailedStarts.qml" }
    readonly property string lastStart: {
        const names = failedStarts.item ? failedStarts.item.names : [], user = users.length ? users[Math.min(current, users.length - 1)].name : ""
        return !user ? "" : names.indexOf(user + ".no-driver") >= 0 ? "no-driver" : names.indexOf(user) >= 0 ? "failed" : ""
    }
    function collect() {
        const out = []
        for (let i = 0; i < inst.count; ++i) {
            const u = inst.objectAt(i)
            if (u) out.push({ name: u.name, realName: u.realName, icon: u.icon, needsPassword: u.needsPassword })
        }
        users = out
    }

    LoginScreen {
        id: ui
        anchors.fill: parent
        wallpaper: config.background ? Qt.resolvedUrl(config.background) : ""
        chosenFont: config.font || ""
        users: main.primary ? main.users : []
        currentUser: main.current
        capsLock: typeof keyboard !== "undefined" && keyboard.capsLock ? keyboard.capsLock.enabled : false
        showPower: main.primary
        sessions: main.sessions
        currentSession: main.sessionIndex
        onSessionChosen: (i) => main.sessionIndex = i
        notice: main.lastStart === "no-driver" ? "Shelf couldn\u2019t start: no graphics driver runs this screen. The details are in .local/state/shelf in your home folder."
              : main.lastStart ? "Shelf couldn\u2019t start last time. Sign in to try again in a simpler way, or choose another desktop in the menu of the power button." : ""
        revealed: main.primary
        // SDDM's keyboard model: the current layout's short name ("us" -> "U.S." style label)
        inputSource: {
            if (typeof keyboard === "undefined" || !keyboard.layouts || !keyboard.layouts.length) return ""
            const l = keyboard.layouts[keyboard.currentLayout]
            const n = l ? (l.shortName || "") : ""
            return n === "us" ? "U.S." : n.toUpperCase()
        }
        // test mode reports no power capabilities; previewPower=true in theme.conf shows the row anyway (screenshots)
        readonly property bool preview: config.previewPower === "true" || config.previewPower === true
        canSuspend: sddm.canSuspend || preview
        canReboot: sddm.canReboot || preview
        canPowerOff: sddm.canPowerOff || preview
        onUserChosen: (i) => { main.current = i; ui.focusField() }
        onSubmitted: (pw) => {
            if (!main.users.length) { failed(); return }
            busy = true
            message = ""
            sddm.login(main.users[main.current].name, pw, main.sessionIndex)
        }
        onSleepRequested: sddm.suspend()
        onRestartRequested: sddm.reboot()
        onShutdownRequested: sddm.powerOff()
        Component.onCompleted: if (main.primary) focusField()
    }
    // Type right away, no click first. SDDM asks for the keyboard once, while its windows are still being mapped, and on
    // its X server (no window manager) that request gets lost with two monitors: nobody has the keyboard then. Ask until
    // this window has it, and again whenever another monitor's window took it (tools/dev/login-focus.py).
    Timer {
        interval: 100
        repeat: true
        triggeredOnStart: true
        running: main.primary && main.Window.window !== null && !main.Window.active
        onTriggered: main.Window.window.requestActivate()
    }
    // LoginScreen keeps what is typed while SDDM checks a password, but Return waits for the answer (queueTries is off): SDDM
    // drops a login without a word when it comes while the last one's helper is still ending.
    Connections {
        target: sddm
        function onLoginFailed() { ui.busy = false; ui.message = ""; ui.failed() }
        function onInformationMessage(m) { ui.message = m }
    }
}
