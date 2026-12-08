import QtQml

// PAM conversation glue for kscreenlocker's `authenticator` (PamAuthenticators).
// respond() only works while PAM is waiting for the secret, so a password typed earlier is held until PAM asks;
// after a failure a fresh conversation starts (as Plasma's lock screen does). A conversation that is already waiting
// is never restarted: restarting mid-conversation can wedge the authenticator (KDE bug 515299).
QtObject {
    property var authenticator: null
    property bool waitingForSecret: false   // PAM asked for the password and nobody has answered yet
    property string pending: ""             // typed before PAM asked

    function start() {
        if (authenticator && !waitingForSecret)
            authenticator.startAuthenticating()
    }
    function submit(password) {
        if (!authenticator)
            return
        if (waitingForSecret) {
            waitingForSecret = false
            authenticator.respond(password)
            return
        }
        pending = password
        authenticator.startAuthenticating()
    }
    // call when authenticator.promptForSecret becomes non-empty
    function secretRequested() {
        if (pending !== "") {
            const p = pending
            pending = ""
            waitingForSecret = false
            authenticator.respond(p)
        } else {
            waitingForSecret = true
        }
    }
    function failed() {
        pending = ""
        waitingForSecret = false
        start()
    }
}
