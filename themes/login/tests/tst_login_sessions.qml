import QtQuick
import QtTest
import "../" as LoginTheme

// Choosing another desktop in the power button's menu, and what the login screen says when Shelf couldn't start.
Item {
    id: stage
    width: 1000; height: 700
TestCase {
    name: "LoginScreenSessions"
    when: windowShown

    Component { id: screenComponent; LoginTheme.LoginScreen { width: 1000; height: 700; showPower: true; users: [{ name: "a", realName: "A" }] } }
    SignalSpy { id: chosen; signalName: "sessionChosen" }

    function test_oneDesktopNeedsNoChoice() {
        const s = createTemporaryObject(screenComponent, stage, { sessions: ["Shelf"] })
        const menu = findChild(s, "powerMenu")
        menu.visible = true
        verify(findChild(s, "session0") === null)
        compare(menu.width, 150)
        compare(menu.height, 3 * 24 + 10)   // as it always was
    }
    function test_choosing() {
        const s = createTemporaryObject(screenComponent, stage, { sessions: ["Plasma (Wayland)", "Shelf", "Shelf (Safe Mode)"], currentSession: 1 })
        chosen.target = s
        chosen.clear()
        const menu = findChild(s, "powerMenu")
        menu.visible = true
        const row = findChild(s, "session2")
        tryVerify(() => row.y > 0)
        mouseClick(row)
        compare(chosen.count, 1)
        compare(chosen.signalArguments[0][0], 2)
        verify(!menu.visible)
        verify(findChild(s, "passwordField").activeFocus)
    }
    function test_notice() {
        const s = createTemporaryObject(screenComponent, stage), notice = findChild(s, "notice")
        verify(!notice.visible)
        s.notice = "Shelf couldn\u2019t start last time. Sign in to try again in a simpler way, or choose another desktop in the menu of the power button."
        verify(notice.visible)
        const face = findChild(s, "whoFace")
        verify(notice.mapToItem(s, 0, notice.height).y < face.mapToItem(s, 0, 0).y)
        verify(notice.y > s.height / 3)      // under the clock
        s.showPower = false                  // the lock screen never says it
        verify(!notice.visible)
    }
}
}
