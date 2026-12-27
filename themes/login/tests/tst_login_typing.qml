import QtQuick
import QtTest
import "../" as LoginTheme

// Every key pressed on the login or lock screen is typed, once and in order, whatever the screen is doing.
Item {
    id: stage
    width: 800; height: 600
TestCase {
    id: testCase
    name: "LoginScreenTyping"
    when: windowShown

    Component { id: screenComponent; LoginTheme.LoginScreen { width: 800; height: 600; users: [{ name: "a", realName: "A" }] } }
    SignalSpy { id: sent; signalName: "submitted" }

    function make(props) {
        const s = createTemporaryObject(screenComponent, stage, props || {})
        sent.target = s
        sent.clear()
        return s
    }
    function passwords() { const out = []; for (let i = 0; i < sent.count; ++i) out.push(sent.signalArguments[i][0]); return out }
    function type(text) { for (const c of text) keyClick(c) }

    function test_firstKeyIsTyped() {        // nobody asked for the focus
        const s = make()
        verify(!s.fieldShown)
        type("abc")
        verify(s.fieldShown)
        keyClick(Qt.Key_Return)
        compare(passwords(), ["abc"])
    }
    function test_hiddenFieldDrawsNothing() {   // its caret would redraw the idle lock screen twice a second
        const s = make(), caret = findChild(s, "caret")
        verify(caret !== null && caret.opacity === 0)
        wait(1200)
        verify(caret.lit && caret.opacity === 0)
        type("a")
        compare(caret.opacity, 1)
        tryCompare(caret, "opacity", 0, 900)
        tryCompare(caret, "opacity", 1, 900)
    }
    function test_silentKeys() {
        const s = make()
        for (const k of [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Escape, Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down, Qt.Key_Shift, Qt.Key_Control,
                         Qt.Key_Alt, Qt.Key_AltGr, Qt.Key_Meta, Qt.Key_F5, Qt.Key_MediaPlay, Qt.Key_VolumeUp, Qt.Key_Home, Qt.Key_End])
            keyClick(k)
        compare(findChild(s, "passwordField").text, "")
        compare(sent.count, 0)
    }
    function test_leavesTheFieldAtOnce() {
        const s = make(), field = findChild(s, "passwordField"), dots = findChild(s, "sentDots")
        type("wrong")
        compare(field.echoMode, TextInput.Password)
        keyClick(Qt.Key_Return)
        compare(field.text, "")
        verify(!field.canUndo, "and can't be brought back")
        verify(dots.visible)
        compare(dots.text, "\u2022".repeat(5))
        s.failed()
        verify(!dots.visible)
    }
    function test_nextTryDuringCheckAndShake() {
        const s = make()
        type("wrong"); keyClick(Qt.Key_Return)
        type("ri")
        s.failed()
        type("g"); wait(100); type("ht")     // while it shakes
        keyClick(Qt.Key_Return)
        compare(passwords(), ["wrong", "right"])
    }
    function test_returnDuringTheCheckOnLogin() {   // waits for the answer, keeps the text
        const s = make()
        type("wrong"); keyClick(Qt.Key_Return); type("right"); keyClick(Qt.Key_Return)
        compare(passwords(), ["wrong"])
        s.failed(); keyClick(Qt.Key_Return)
        compare(passwords(), ["wrong", "right"])
    }
    function test_returnDuringTheCheckOnLock() {    // UnlockFlow holds it
        const s = make({ queueTries: true })
        type("wrong"); keyClick(Qt.Key_Return); keyClick(Qt.Key_Return); type("right"); keyClick(Qt.Key_Return)
        compare(passwords(), ["wrong", "right"])
        s.failed(true)
        verify(s.checking)
        s.failed(false)
        verify(!s.checking)
    }
}
}
