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
        signal failed(int kind)
        property Timer ask: Timer { interval: 20; onTriggered: parent.promptForSecret = "Password: " }
        function startAuthenticating() { starts++; ask.restart() }
        function respond(pw) {
            if (promptForSecret === "") { notReady++; return }   // the real worker drops it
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
}
