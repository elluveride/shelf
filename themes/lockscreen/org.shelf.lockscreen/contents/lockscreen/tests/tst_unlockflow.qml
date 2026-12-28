import QtQuick
import QtTest
import "../" as Lock

// kscreenlocker's PamAuthenticators only accepts respond() while PAM is waiting for the secret. The first Shelf lock
// screen answered whenever Enter was pressed and started PAM only once, so on a real VM unlock it logged
// "Worker not ready yet, cannot authenticate." and the screen stayed locked.
TestCase {
    name: "UnlockFlow"

    // Stand-in for PamAuthenticators: PAM asks for the secret a moment after startAuthenticating().
    component FakeAuth: QtObject {
        property string promptForSecret: ""
        property var responses: []
        property int starts: 0
        property int notReady: 0
        property bool busy: false
        property int stops: 0
        property bool ready: true
        property bool deaf: false                                // PAM fails before it asks
        signal failed(int kind)
        id: fake
        property bool open: false   // set after the signal, as in PamAuthenticator::promptInternal()
        property Timer ask: Timer { interval: 20; onTriggered: { fake.open = false; fake.promptForSecret = "Password: "; fake.open = true } }
        function startAuthenticating() { starts++; if (ready && promptForSecret === "" && !deaf) ask.restart() }
        function stopAuthenticating() { stops++; ask.stop(); promptForSecret = "" }
        function respond(pw) {
            if (promptForSecret === "" || !open) { notReady++; return }   // the real worker drops it
            responses = responses.concat([pw])
            promptForSecret = ""
        }
    }

    Component { id: authComp; FakeAuth {} }
    Component { id: flowComp; Lock.UnlockFlow {} }

    function make() {
        const auth = createTemporaryObject(authComp, this)
        const flow = createTemporaryObject(flowComp, this, { authenticator: auth })
        auth.promptForSecretChanged.connect(() => { if (auth.promptForSecret !== "") flow.secretRequested() })
        return [auth, flow]
    }

    function test_enterBeforePamAsks() {
        const [auth, flow] = make()
        flow.submit("tester")            // no conversation running yet
        compare(auth.notReady, 0)
        tryCompare(auth, "responses", ["tester"])
        compare(auth.starts, 1)
    }

    function test_enterAfterPamAsked() {
        const [auth, flow] = make()
        flow.start()
        tryCompare(auth, "promptForSecret", "Password: ")
        flow.submit("tester")
        compare(auth.responses, ["tester"])
        compare(auth.starts, 1)           // no restart while PAM is waiting (restarting mid-conversation wedges it)
        compare(auth.notReady, 0)
    }

    function test_retryAfterWrongPassword() {
        const [auth, flow] = make()
        flow.submit("wrong")
        tryCompare(auth, "responses", ["wrong"])
        flow.failed()                     // greeter's failed(0): start a fresh conversation, as Plasma's lock screen does
        tryCompare(auth, "promptForSecret", "Password: ")
        flow.submit("tester")
        compare(auth.responses, ["wrong", "tester"])
        compare(auth.notReady, 0)
    }

    function test_sentDuringTheCheck() {
        const [auth, flow] = make()
        flow.submit("wrong")
        tryCompare(auth, "responses", ["wrong"])
        flow.submit("again")                 // two of them: the last one counts
        flow.submit("tester")
        compare(auth.responses, ["wrong"], "one conversation, one password")
        verify(flow.failed())
        tryCompare(auth, "responses", ["wrong", "tester"])
        verify(!flow.failed(), "tried once, not for ever")
        tryCompare(auth, "promptForSecret", "Password: ")
        wait(400)
        compare(auth.responses, ["wrong", "tester"])
        compare(auth.notReady, 0)
    }

    function test_pamThatFailsWithoutAsking() {   // a locked account: no loop of failures
        const [auth, flow] = make()
        auth.deaf = true
        flow.submit("tester")
        verify(!flow.failed())
        compare(flow.pending, "")
        wait(600)
        compare(auth.starts, 2)              // the first and the fresh one
    }

    function test_workerNotReadyYet() {      // typed the moment the greeter came up
        const [auth, flow] = make()
        auth.ready = false
        flow.submit("tester")
        wait(600)
        compare(auth.stops, 0, "a worker that is starting is left alone")
        auth.ready = true
        tryCompare(auth, "responses", ["tester"])
    }

    function test_twoDisplaysOneConversation() {
        const [auth, a] = make()
        const b = createTemporaryObject(flowComp, this, { authenticator: auth })
        auth.promptForSecretChanged.connect(() => { if (auth.promptForSecret !== "") b.secretRequested() })
        a.start()
        tryVerify(() => a.waitingForSecret && b.waitingForSecret)
        a.submit("wrong")
        tryVerify(() => b.checking)
        verify(!b.waitingForSecret)
        b.submit("tester")
        compare(auth.responses, ["wrong"])
        auth.failed(0)
        verify(!a.failed())
        verify(b.failed())
        tryCompare(auth, "responses", ["wrong", "tester"])
        compare(auth.notReady, 0)
        tryVerify(() => a.checking && !a.waitingForSecret)
    }

    function test_displayPluggedInAfterPamAsked() {
        const [auth, a] = make()
        a.start()
        tryCompare(auth, "promptForSecret", "Password: ")
        const late = createTemporaryObject(flowComp, this, { authenticator: auth })
        auth.promptForSecretChanged.connect(() => { if (auth.promptForSecret !== "") late.secretRequested() })
        late.submit("tester")
        tryCompare(auth, "responses", ["tester"])
        compare(auth.stops, 1)
    }

    function test_secondFactor() {           // PAM asks again without a failure
        const [auth, flow] = make()
        flow.submit("tester")
        tryCompare(auth, "responses", ["tester"])
        auth.promptForSecret = "Code: "; auth.open = true
        verify(flow.waitingForSecret)
        flow.submit("123456")
        compare(auth.responses, ["tester", "123456"])
    }
}
