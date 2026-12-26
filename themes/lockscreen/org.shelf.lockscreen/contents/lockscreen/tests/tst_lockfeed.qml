import QtQuick
import QtTest
import QtCore

// The feed may never stand between the owner and his desktop: whatever happens to LockFeed.qml or its file, the lock
// screen loads, takes the password and hands it to PAM.
Item {
    id: stage   // a TestCase is invisible, and so is whatever it parents: clicks need a real parent
    width: 1440; height: 900
TestCase {
    id: testCase
    name: "LockFeed"
    when: windowShown

    QtObject {
        id: authenticator
        property string promptForSecret: ""
        property bool busy: false
        property string errorMessage: ""
        property string infoMessage: ""
        property var responses: []
        signal failed(int kind)
        signal succeeded()
        function startAuthenticating() { promptForSecret = "Password: " }
        function respond(pw) { responses = responses.concat([pw]); promptForSecret = "" }
    }
    Component { id: writer; Settings { category: "Lock" } }

    function findByName(item, name) {
        if (item.objectName === name) return item
        for (let i = 0; i < item.children.length; ++i) {
            const r = findByName(item.children[i], name)
            if (r) return r
        }
        return null
    }
    function count(item, name) {
        let n = item.objectName === name ? 1 : 0
        for (let i = 0; i < item.children.length; ++i) n += count(item.children[i], name)
        return n
    }
    function settings(file) {
        return createTemporaryObject(writer, testCase, { location: StandardPaths.writableLocation(StandardPaths.RuntimeLocation) + "/shelf-lock/" + file })
    }
    function put(file, key, value) {
        const s = settings(file)
        s.setValue(key, value)
        s.sync()
    }
    function init() {
        put("guard.ini", "starts", 0)
        put("feed.ini", "feed", "")
        authenticator.promptForSecret = ""
        authenticator.responses = []
    }
    function make(props) {
        const c = Qt.createComponent(Qt.resolvedUrl("../LockScreen.qml"))
        tryVerify(() => c.status !== Component.Loading)
        verify(c.status === Component.Ready, c.errorString())
        const o = createTemporaryObject(c, stage, Object.assign({ width: 1440, height: 900 }, props))
        verify(o !== null)
        o.viewVisible = true   // the greeter sets it after the first frame
        return o
    }
    function unlocks(o) {
        o.reveal()
        findByName(o, "lockLoginUi").submitted("tester")
        compare(authenticator.responses, ["tester"])
    }

    function test_showsPlayerAndNotifications() {
        put("feed.ini", "feed", JSON.stringify({ player: { title: "Song", artist: "Band", art: "", playing: true, next: true, previous: false },
            notifications: [{ app: "Messages", time: Date.now(), icon: "" }, { app: "Mail", title: "Hi", body: "<b>x</b>", time: Date.now(), icon: "" }] }))
        const o = make({})
        tryVerify(() => findByName(o, "lockFeed") !== null)
        tryVerify(() => count(o, "lockNotification") === 2)
        verify(findByName(o, "lockNowPlaying").visible)
        mouseClick(findByName(o, "lockPlayPause"))
        const sent = String(settings("command.ini").value("command", ""))
        verify(/^\d+:playpause$/.test(sent), sent)
        unlocks(o)
    }

    function test_progressAndSeeking() {
        const player = { title: "I <3 <b>U</b>", artist: "Band", art: "", playing: true, next: true, previous: true, length: 200, position: 60, at: Date.now() - 5000, seek: true }
        put("feed.ini", "feed", JSON.stringify({ player: player }))
        const o = make({})
        tryVerify(() => findByName(o, "lockProgress") !== null && findByName(o, "lockProgress").visible)
        const p = findByName(o, "lockProgress"), bar = findByName(o, "lockSeek")
        verify(p.at >= 64.5 && p.at < 69, p.at)          // counted on from the time in the feed
        tryVerify(() => p.at > 67, 5000)
        mouseClick(bar, bar.width / 2, bar.height / 2)
        const sent = String(settings("command.ini").value("command", ""))
        verify(/^\d+:seek:(9\d|10\d)\.\d$/.test(sent), sent)
        verify(p.at > 90)                                // stays there until the player has followed
        unlocks(o)
        put("feed.ini", "feed", JSON.stringify({ player: Object.assign({}, player, { length: 0 }) }))
        tryVerify(() => !p.visible, 5000)                // a live stream
        put("feed.ini", "feed", JSON.stringify({ player: Object.assign({}, player, { seek: false, toggle: false }) }))
        tryVerify(() => p.visible && !bar.enabled && !findByName(o, "lockPlayPause").enabled, 5000)
    }

    function test_brokenFeedFile_data() {
        return [{ tag: "garbage", feed: "{nope" }, { tag: "wrong types", feed: '{"player": 5, "notifications": {"a": 1}, "dark": []}' },
                { tag: "nulls", feed: '{"player": {"title": null, "art": {}}, "notifications": [{"time": "x", "icon": 4}, {}, null]}' },
                { tag: "not an object", feed: "7" }]
    }
    function test_brokenFeedFile(row) {
        put("feed.ini", "feed", row.feed)
        const o = make({})
        tryVerify(() => findByName(o, "lockFeed") !== null)
        wait(100)
        unlocks(o)
    }

    function test_switchUser() {
        put("feed.ini", "feed", JSON.stringify({ switchUser: true, switchProblem: "" }))
        put("command.ini", "command", "")
        const o = make({})
        tryVerify(() => findByName(o, "lockSwitchUser") !== null)
        const button = findByName(o, "lockSwitchUser")
        tryVerify(() => button.visible)
        verify(!button.activeFocus)          // the password field keeps the keyboard
        const command = () => { const s = settings("command.ini"); s.sync(); return String(s.value("command", "")) }
        mouseClick(button)
        tryVerify(() => command().endsWith(":switchuser"))
        // Tab leads there, Return presses it, and what is typed goes to the password
        put("command.ini", "command", "")
        o.reveal()
        keyClick(Qt.Key_Tab)
        verify(button.activeFocus)
        keyClick(Qt.Key_Return)
        tryVerify(() => command().endsWith(":switchuser"))
        compare(authenticator.responses, [])
        keyClick("a"); keyClick("b")
        verify(!button.activeFocus)
        keyClick(Qt.Key_Return)
        compare(authenticator.responses, ["ab"])
    }
    function test_noSwitchUserAlone() {
        put("feed.ini", "feed", JSON.stringify({ dark: true }))
        const o = make({})
        tryVerify(() => findByName(o, "lockFeed") !== null)
        wait(1200)
        compare(findByName(o, "lockSwitchUser").visible, false)
        unlocks(o)
    }

    function test_brokenFeedQml_data() {
        return [{ tag: "missing", source: "nowhere.qml" }, { tag: "syntax error", source: "broken/Syntax.qml" },
                { tag: "throws", source: "broken/Throws.qml" }]
    }
    function test_brokenFeedQml(row) {
        const o = make({ feedSource: Qt.resolvedUrl(row.source) })
        wait(300)
        unlocks(o)
    }

    function test_repeatedStartsLeaveTheFeedOut() {
        for (let i = 0; i < 2 * Qt.application.screens.length; ++i) {
            const o = make({})
            tryVerify(() => findByName(o, "lockFeed") !== null)
        }
        const last = make({})   // the third greeter during one lock: the first two went down
        wait(300)
        compare(findByName(last, "lockFeed"), null)
        unlocks(last)
    }
}
}
