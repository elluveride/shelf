import QtQml
import "unlock"

// PAM conversation glue for kscreenlocker's `authenticator` (PamAuthenticators). The answer is PAM's and kscreenlocker's
// alone; this only decides when a typed password can be handed over.
//  - respond() only works while PAM is waiting for the secret, so a password sent earlier is held until PAM asks. And not in
//    the same breath: PamAuthenticator announces the question before it notes that it is open, and drops an answer given
//    from inside that signal without a word.
//  - After a failure a fresh conversation starts (as Plasma's lock screen does), with the password that was sent during the
//    check, if there was one. One conversation gets one password: PAM that fails without asking ends it.
//  - A conversation that is already waiting is never restarted: startAuthenticating() leaves a running one alone.
//  - It can't get stuck: when PAM neither asks nor works on an answer, the conversation is thrown away for a new one.
QtObject {
    id: flow
    property var authenticator: null
    property bool waitingForSecret: false   // PAM asked for the password and nobody has answered yet
    property bool checking: false           // PAM has an answer, from this display or another
    property string pending: ""             // sent before PAM asked
    property string next: ""                // sent while PAM checked the last one
    property string held: ""                // PAM has asked; answered as soon as it listens
    readonly property bool idle: waitingForSecret && held === ""
    property real answeredAt: 0
    signal unanswered()                     // PAM never asked: the password is dropped

    function start() {
        if (authenticator && !waitingForSecret && !checking)
            authenticator.startAuthenticating()
    }
    function submit(password) {
        if (!authenticator)
            return
        if (checking && Date.now() - answeredAt > 30000)   // no PAM takes that long: it never got the answer
            anew()
        if (checking) {
            next = password
        } else if (waitingForSecret) {
            answer(password)
        } else {
            pending = password
            patience.left = 40
            authenticator.startAuthenticating()
        }
    }
    function answer(password) {
        waitingForSecret = false
        checking = true
        answeredAt = Date.now()
        authenticator.respond(password)
        Answers.given(flow)
    }
    // call when authenticator.promptForSecret becomes non-empty
    function secretRequested() {
        held = pending || next
        pending = ""
        next = ""
        checking = false
        waitingForSecret = true
        if (held !== "")
            Qt.callLater(answerHeld)
    }
    function answerHeld() {
        const p = held
        held = ""
        if (p !== "")
            submit(p)
    }
    // true: the password sent during the check is tried now
    function failed() {
        pending = next
        next = ""
        held = ""
        waitingForSecret = false
        checking = false
        patience.left = 40
        start()
        return pending !== ""
    }
    function anew() {
        waitingForSecret = false
        checking = false
        if (typeof authenticator.stopAuthenticating === "function")
            authenticator.stopAuthenticating()
    }

    property Connections others: Connections {
        target: Answers
        function onGiven(who) {
            if (who === flow || !who || who.authenticator !== flow.authenticator || !who.checking)
                return
            flow.waitingForSecret = false
            flow.checking = true
            flow.answeredAt = who.answeredAt
        }
    }
    // The greeter's worker may not be ready for the first call: ask again. And a display that was plugged in after PAM asked
    // never heard it: the question is there and PAM isn't working towards another one, so that conversation can go.
    property Timer patience: Timer {
        property int left: 0
        interval: 250
        repeat: true
        running: flow.pending !== "" && !flow.checking
        onTriggered: {
            if (flow.authenticator.busy === true)   // e.g. a fingerprint reader that comes before the password
                return
            if (--left <= 0) {
                flow.pending = ""
                flow.unanswered()
                return
            }
            if (flow.authenticator.promptForSecret !== "")
                flow.anew()
            flow.authenticator.startAuthenticating()
        }
    }
}
