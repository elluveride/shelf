import QtQuick
import QtTest
import QtCore

// The screen saver is a picture on the lock screen and nothing more: whether it is off, runs, is broken or never ends its
// fade, the lock screen below loads, comes back at the first key or movement, and takes the password.
Item {
    id: stage
    width: 1440; height: 900
TestCase {
    id: testCase
    name: "ScreenSaver"
    when: windowShown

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
        function startAuthenticating() { starts++; promptForSecret = "Password: " }
        function respond(pw) { responses = responses.concat([pw]); promptForSecret = "" }
    }
    Component { id: writer; Settings {} }
    Component { id: fakeSaver; Item { objectName: "lockSaver"; property bool over: false; signal ending(bool here) } }

    function findByName(item, name) {
        if (item.objectName === name) return item
        for (let i = 0; i < item.children.length; ++i) {
            const r = findByName(item.children[i], name)
            if (r) return r
        }
        return null
    }
    function write(file, category, values) {
        const s = writer.createObject(stage, { category: category, location: file })
        for (const k in values) s.setValue(k, values[k])
        s.sync(); s.destroy()
    }
    readonly property url conf: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/shelf/shell.conf"
    readonly property url run: StandardPaths.writableLocation(StandardPaths.RuntimeLocation) + "/shelf-lock"
    function init() {
        authenticator.promptForSecret = ""; authenticator.starts = 0; authenticator.responses = []
        write(conf, "ScreenSaver", { enabled: false, displays: "all", clock: true })
        write(run + "/guard.ini", "Lock", { saverStarts: 0, saverRequest: 0, starts: 0 })
        write(run + "/saver.ini", "Saver", { start: 0 })
    }
    function lockScreen() {
        const c = Qt.createComponent(Qt.resolvedUrl("../LockScreen.qml"))
        verify(c.status === Component.Ready, c.errorString())
        const o = createTemporaryObject(c, stage, { width: 1440, height: 900 })
        verify(o !== null)
        return o
    }
    function unlocks(o) {
        o.reveal()
        compare(authenticator.promptForSecret, "Password: ")
        findByName(o, "lockLoginUi").submitted("tester")
        compare(authenticator.responses, ["tester"])
    }

    readonly property var idle: ["greet", "--graceTime", "5000"]
    readonly property var byLock: ["greet", "--immediateLock", "--graceTime", "5000"]
    function test_whenItStarts() {
        let o = lockScreen()
        verify(!o.saverWanted(false, idle), "off is the default")
        write(conf, "ScreenSaver", { enabled: true })
        o = lockScreen()
        verify(o.saverWanted(false, idle))
        verify(!o.saverWanted(false, byLock), "Lock Screen, sleep and a restarted KWin show the lock screen")
        verify(!o.saverWanted(true, idle), "kscreenlocker restarts a greeter that crashed with software rendering")
        // chosen by hand: also when it is off, and only the lock that follows at once
        write(conf, "ScreenSaver", { enabled: false })
        write(run + "/saver.ini", "Saver", { start: Date.now() })
        o = lockScreen()
        verify(o.saverWanted(false, byLock))
        verify(!o.saverWanted(true, byLock))
        write(run + "/saver.ini", "Saver", { start: Date.now() - 60000 })
        o = lockScreen()
        verify(!o.saverWanted(false, byLock), "an old note")
    }
    function test_greetersThatKeepDying() {
        write(conf, "ScreenSaver", { enabled: true })
        const o = lockScreen()
        let n = 0
        while (n < 50 && o.saverWanted(false, idle)) ++n
        verify(n <= 4 * Qt.application.screens.length, n)
    }
    function test_offLoadsNothing() {
        const o = lockScreen()
        o.viewVisible = true
        wait(200)
        verify(findByName(o, "lockSaverLoader").item === null)
        unlocks(o)
    }
    function test_brokenSaver_data() { return [{ tag: "syntax", file: "broken/Syntax.qml" }, { tag: "throws", file: "broken/Throws.qml" }, { tag: "missing", file: "nowhere.qml" }] }
    function test_brokenSaver(data) {
        ignoreWarning(/.*/)
        const o = lockScreen()
        o.viewVisible = true
        findByName(o, "lockSaverLoader").source = Qt.resolvedUrl(data.file)
        wait(200)
        unlocks(o)
    }
    function test_goesWithoutItsHelp() {   // whatever is loaded is gone 0.6 s after it was told to end
        const o = lockScreen(), loader = findByName(o, "lockSaverLoader")
        o.viewVisible = true
        loader.sourceComponent = fakeSaver
        verify(loader.item !== null)
        loader.item.ending(true)
        compare(authenticator.starts, 1)
        verify(!loader.enabled)
        tryVerify(() => loader.item === null, 2000)
        findByName(o, "lockLoginUi").submitted("tester")
        compare(authenticator.responses, ["tester"])
    }
    Component { id: pictureOnly; Loader { source: Qt.resolvedUrl("../saver/SaverPicture.qml"); width: 1440; height: 900 } }
    function test_pictureNeverShowsAnEdge() {
        ignoreWarning(/.*/)
        const l = createTemporaryObject(pictureOnly, stage), p = l.item
        verify(p !== null)
        for (p.t = 0; p.t < 2000; p.t += 3.7) {
            const spareX = p.grow * p.width / 2, spareY = p.grow * p.height / 2, frame = p.children[1]
            verify(frame.scale >= 1 && Math.abs(frame.x) <= spareX + 0.001 && Math.abs(frame.y) <= spareY + 0.001, p.t)
        }
    }
    function test_dayAndNight() {
        ignoreWarning(/.*/)
        const p = createTemporaryObject(pictureOnly, stage).item
        const at = (h, m) => p.nightAt(new Date(2026, 5, 1, h, m))
        compare([at(0, 0), at(6, 30), at(7, 30), at(12, 0), at(18, 30), at(19, 30), at(23, 59)], [1, 1, 0, 0, 0, 1, 1])
        fuzzyCompare(at(7, 0), 0.5, 0.01); fuzzyCompare(at(19, 0), 0.5, 0.01)   // where the automatic appearance changes
    }
    // SaverState is one per process, so the whole life of a saver is one test: movement, two displays, a third one later
    function test_zz_endsEverywhere() {
        const a = lockScreen(), b = lockScreen()
        for (const o of [a, b]) {
            o.viewVisible = true
            findByName(o, "lockSaverLoader").source = o.saverSource
            verify(findByName(o, "lockSaver") !== null)
        }
        const saver = findByName(b, "lockSaver"), picture = findByName(b, "saverPicture")
        verify(!saver.over)
        // no wallpaper in this test's cache: it must not cover the lock screen with nothing
        tryVerify(() => findByName(b, "lockSaverLoader").item === null || saver.over, 3000)
        tryVerify(() => findByName(a, "lockSaverLoader").item === null, 3000)
        compare(authenticator.starts, 0, "nobody was there: no password is asked for")
        const c = lockScreen()   // plugged in after it ended
        c.viewVisible = true
        findByName(c, "lockSaverLoader").source = c.saverSource
        tryVerify(() => findByName(c, "lockSaverLoader").item === null, 3000)
        unlocks(c)
    }
}
}
