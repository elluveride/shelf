import QtQuick
import QtTest

// kscreenlocker silently swaps in its built-in locker when this package's QML fails to load, so a broken
// LockScreen.qml (e.g. a duplicate handler) only shows up as "the wrong lock screen" on a real machine.
// It also must not start PAM when it appears (the greeter's worker isn't ready yet and the authenticator wedges).
TestCase {
    id: testCase
    name: "LockScreenLoads"
    when: windowShown

    // Resolved by LockScreen.qml as the greeter's context property `authenticator`.
    QtObject {
        id: authenticator
        property string promptForSecret: ""
        property bool busy: false
        property string errorMessage: ""
        property string infoMessage: ""
        property int starts: 0
        property var responses: []
        signal failed(int kind)
        signal succeeded()
        property Timer ask: Timer { interval: 20; onTriggered: authenticator.promptForSecret = "Password: " }
        function startAuthenticating() { starts++; ask.restart() }
        function respond(pw) { if (promptForSecret === "") return; responses = responses.concat([pw]); promptForSecret = "" }
    }

    function findByName(item, name) {
        if (item.objectName === name) return item
        for (let i = 0; i < item.children.length; ++i) {
            const r = findByName(item.children[i], name)
            if (r) return r
        }
        return null
    }

    function test_lockScreenCompilesAndUnlocks() {
        const c = Qt.createComponent(Qt.resolvedUrl("../LockScreen.qml"))
        tryVerify(() => c.status !== Component.Loading)
        verify(c.status === Component.Ready, c.errorString())
        const o = createTemporaryObject(c, testCase, { width: 800, height: 600 })
        verify(o !== null, "LockScreen.qml failed to instantiate")

        o.viewVisible = true
        wait(100)
        compare(authenticator.starts, 0, "PAM must not start before the user does anything")

        o.reveal()                                   // first click / key press
        compare(authenticator.starts, 1)
        tryCompare(authenticator, "promptForSecret", "Password: ")
        findByName(o, "lockLoginUi").submitted("tester")
        compare(authenticator.responses, ["tester"])
    }
}
