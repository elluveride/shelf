import QtQuick
import QtCore

// The wallpaper screen saver over the lock screen. It is only a picture: kscreenlocker's greeter is running and the session
// is protected before this file is even read, and what needs a password and when is kscreenlocker's business alone.
// Before the password is due KWin itself takes the lock screen away at the first key or movement; after that, the same key
// or movement ends the saver here and the lock screen below is there, as it always was.
// LockScreen.qml unloads this whatever happens in here: see endSaver() there.
Item {
    id: saver
    objectName: "lockSaver"
    signal ending(bool here)              // here: the key or movement was on this display
    property bool endedByKey: false
    property bool over: SaverState.ended  // a display plugged in later doesn't start it again
    property bool shown: false
    opacity: shown && !over ? 1 : 0
    // design/tokens.json motion.saverInMs, saverOutMs and curves.easeInOut (tools/tests/test_screensaver.py)
    readonly property int saverInMs: 1000
    readonly property int saverOutMs: 300
    // while no password is due KWin fades the desktop out over this screen (shelf-glass saverfade.cpp): the saver is simply
    // there below it, or the password field would shine through. Any other time it fades in over the lock screen.
    readonly property bool underDesktop: Qt.application.arguments.indexOf("--graceTime") >= 0 && Qt.application.arguments.indexOf("--immediateLock") < 0
    Behavior on opacity {
        enabled: saver.over || !saver.underDesktop
        NumberAnimation {
            duration: saver.over ? saver.saverOutMs : saver.saverInMs
            easing.type: Easing.BezierSpline; easing.bezierCurve: [0.42, 0, 0.58, 1, 1, 1]
        }
    }

    Settings { id: preferences; category: "ScreenSaver"; location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/shelf/shell.conf" }
    Settings { id: lockPreferences; category: "LockScreen"; location: preferences.location }
    Settings { id: appearance; category: "Appearance"; location: preferences.location }
    Settings { id: accessibility; category: "Accessibility"; location: preferences.location }
    // which pictures and which display is the main one: shelf-shell writes it (ShellState.publishSaver)
    Settings { id: published; category: "Saver"; location: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/saver.ini" }
    function flag(settings, key, fallback) {
        const v = settings.value(key, fallback)
        return typeof v === "string" ? v.toLowerCase() === "true" || v === "1" : v === true || v === 1
    }
    readonly property url desktopPicture: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
    function file(key) {
        const path = String(published.value(key, ""))
        return path.startsWith("/") ? "file://" + path.split("/").map(encodeURIComponent).join("/") : desktopPicture
    }
    function staysBlack() {
        if (preferences.value("displays", "all") !== "main")
            return false
        const main = String(published.value("main", "")), screens = Qt.application.screens
        for (let i = 0; i < screens.length; ++i)
            if (screens[i].name === main)
                return Screen.name !== main
        return false   // the main display isn't plugged in: show it on all
    }

    SaverPicture {
        id: picture
        objectName: "saverPicture"
        anchors.fill: parent
        playing: saver.shown && !saver.over
        onReadyChanged: if (ready) saver.shown = true
        onFailedChanged: if (failed) saver.end(false)   // no picture: the lock screen
    }

    function end(here) {
        if (over)
            return
        ending(here)               // this display's lock screen first: it takes the keyboard
        SaverState.ended = true
        over = true                // whatever became of the binding
    }
    onOverChanged: if (over) ending(false)

    property point from: Qt.point(-1, -1)
    Timer { id: settle; interval: 1000; running: saver.shown }   // the movement that started it, into a hot corner
    MouseArea {
        anchors.fill: parent
        enabled: !saver.over
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        cursorShape: Qt.BlankCursor
        onPressed: saver.end(true)
        onWheel: saver.end(true)
        onPositionChanged: (m) => {   // the first position is where the pointer rests, not a movement
            if (saver.from.x < 0 || settle.running)
                saver.from = Qt.point(m.x, m.y)
            else if (Math.abs(m.x - saver.from.x) + Math.abs(m.y - saver.from.y) > 4)
                saver.end(true)
        }
    }
    // the key that ends it is not typed into the password
    Keys.onPressed: (e) => { e.accepted = true; saver.endedByKey = true; saver.end(true) }

    // Displays that were turned off come back with the lock screen, as on a Mac. KWin keeps the key that wakes them, so with
    // the saver still here it would take a second one. No frame for a while = they are off; a still picture asks for one.
    Timer { id: alive; interval: 3000; running: saver.shown && !saver.over && !picture.blank; onTriggered: saver.end(false) }
    Timer { interval: 1000; repeat: true; running: alive.running && !picture.moving; onTriggered: if (saver.Window.window) saver.Window.window.update() }
    Connections {
        target: alive.running ? saver.Window.window : null
        ignoreUnknownSignals: true
        function onFrameSwapped() { alive.restart() }
    }

    Component.onCompleted: {
        picture.clockVisible = flag(preferences, "clock", true)
        picture.chosenFont = String(appearance.value("font", "") || "")
        picture.clockWeight = lockPreferences.value("clockWeight", "light")
        picture.still = flag(accessibility, "reduceMotion", false)
        picture.light = file("light")
        picture.dark = file("dark")
        picture.blank = staysBlack()
        if (!over)
            forceActiveFocus()
    }
}
