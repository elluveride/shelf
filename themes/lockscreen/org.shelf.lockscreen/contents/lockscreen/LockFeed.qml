import QtQuick
import QtCore

// Now Playing and notifications on the lock screen (IDEA.md 5.9). Decoration only: LockScreen.qml loads it after the
// password UI is up, through a Loader, and unlocking works the same without it. It never takes keyboard focus by itself: only
// Tab leads from the password field to Switch User, and anything typed there goes back to the field.
// shelf-shell writes the feed (shell/backend/lockfeed.h) and has already applied "Show previews": what isn't in the
// file can't be shown here. Plain QtQuick like the rest of the lock screen; texts are PlainText and pictures are PNGs
// the shell re-encoded.
Item {
    id: feed
    objectName: "lockFeed"
    property url directory
    property var player: null
    property var notifications: []
    property bool dark: true
    property bool switchUser: false        // a second person can log in here
    property string switchProblem: ""
    signal typed(string text)
    property string chosenFont: ""
    readonly property string textFamily: chosenFont !== "" && Qt.fontFamilies().indexOf(chosenFont) >= 0 ? chosenFont
                                         : Qt.fontFamilies().indexOf("SF Pro Text") >= 0 ? "SF Pro Text" : Qt.fontFamilies().indexOf("Inter") >= 0 ? "Inter" : "sans-serif"
    readonly property color ink: dark ? "white" : "black"
    readonly property color ink2: dark ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(0, 0, 0, 0.55)
    property string raw: ""
    property date now: new Date()

    Settings { id: source; category: "Lock"; location: feed.directory + "/feed.ini" }
    Settings { id: commands; category: "Lock"; location: feed.directory + "/command.ini" }
    function send(what) { commands.setValue("command", Date.now() + ":" + what); commands.sync() }

    function text(v) { return typeof v === "string" ? v : "" }
    function number(v) { return typeof v === "number" && isFinite(v) ? v : 0 }
    function clock(s) {
        const t = Math.max(0, Math.floor(s)), h = Math.floor(t / 3600), m = Math.floor(t / 60) % 60, two = (n) => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(t % 60) : m + ":" + two(t % 60)
    }
    function picture(v) { return text(v).startsWith("/") ? "file://" + v : "" }
    function read() {
        now = new Date()
        source.sync()   // re-reads the file when it changed
        const s = String(source.value("feed", ""))
        if (s === raw) return
        raw = s
        let f = {}
        try { f = JSON.parse(s) || {} } catch (e) { f = {} }   // half-written or empty: show nothing
        player = f.player && typeof f.player === "object" ? f.player : null
        notifications = Array.isArray(f.notifications) ? f.notifications.filter((n) => n && typeof n === "object").slice(0, 6) : []
        dark = f.dark !== false
        switchUser = f.switchUser === true
        switchProblem = text(f.switchProblem)
    }
    Timer { interval: 1000; running: true; repeat: true; triggeredOnStart: true; onTriggered: feed.read() }

    function ago(ms) {
        const m = Math.floor((now.getTime() - Number(ms)) / 60000)
        return !(m >= 1) ? "now" : m < 60 ? m + "m ago" : Math.floor(m / 60) + "h ago"
    }

    component Card: Rectangle {
        width: 344; radius: 22
        color: feed.dark ? Qt.rgba(0.11, 0.11, 0.13, 0.62) : Qt.rgba(1, 1, 1, 0.72)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, feed.dark ? 0.14 : 0.45)
    }
    component Label: Text {
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: feed.ink
        font { family: feed.textFamily; pixelSize: 13 }
    }

    // ---- notifications, newest first, under the clock
    Column {
        id: list
        anchors.horizontalCenter: parent.horizontalCenter
        y: feed.height * 0.2406 + 34
        spacing: 8
        readonly property int room: Math.max(0, Math.floor((nowPlaying.y - 8 - y) / 70))
        Repeater {
            model: feed.notifications.slice(0, list.room)
            Card {
                id: note
                required property var modelData
                readonly property bool preview: feed.text(modelData.title) !== "" || feed.text(modelData.body) !== ""
                objectName: "lockNotification"
                height: 62
                Image {
                    id: icon
                    x: 12; anchors.verticalCenter: parent.verticalCenter
                    width: 36; height: 36
                    source: feed.picture(note.modelData.icon)
                    sourceSize: Qt.size(72, 72)
                    asynchronous: true
                }
                Column {
                    anchors { left: icon.right; leftMargin: 10; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Item {
                        width: parent.width; height: title.implicitHeight
                        Label {
                            id: title
                            anchors { left: parent.left; right: when.left; rightMargin: 8 }
                            text: note.preview ? feed.text(note.modelData.title) || feed.text(note.modelData.app) : feed.text(note.modelData.app)
                            font.weight: Font.DemiBold
                        }
                        Label {
                            id: when
                            anchors { right: parent.right; baseline: title.baseline }
                            text: feed.ago(note.modelData.time)
                            font.pixelSize: 11
                            color: feed.ink2
                        }
                    }
                    Label {
                        width: parent.width
                        text: note.preview ? feed.text(note.modelData.body) : "Notification"
                        visible: text !== ""
                    }
                }
            }
        }
    }

    // ---- Switch User, below the password field: shelf-shell opens the login window, this screen stays locked
    Item {
        id: switchButton
        objectName: "lockSwitchUser"
        visible: feed.switchUser
        anchors.horizontalCenter: parent.horizontalCenter
        y: feed.height - 28
        width: switchLabel.implicitWidth + 24; height: 22
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: "Switch User"
        Accessible.onPressAction: press()
        function press() { feed.send("switchuser") }
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Space || e.key === Qt.Key_Return || e.key === Qt.Key_Enter) press()
            else if (e.text !== "" && e.text >= " " && e.text !== "\x7f") feed.typed(e.text)
            else return
            e.accepted = true
        }
        Rectangle {
            anchors.fill: parent; radius: height / 2
            color: Qt.rgba(1, 1, 1, switchPress.pressed ? 0.32 : switchHover.hovered ? 0.2 : 0)
            border.width: switchButton.activeFocus ? 2 : 0; border.color: "white"
        }
        Text {
            id: switchLabel
            anchors.centerIn: parent
            text: "Switch User"
            font { family: feed.textFamily; pixelSize: 12; weight: Font.DemiBold }
            color: Qt.rgba(1, 1, 1, 0.85)
        }
        HoverHandler { id: switchHover }
        MouseArea { id: switchPress; anchors.fill: parent; onClicked: switchButton.press() }
    }
    Text {
        objectName: "lockSwitchProblem"
        visible: text !== ""
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 40 }
        width: Math.min(parent.width - 40, 600)
        horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
        text: feed.switchProblem
        textFormat: Text.PlainText
        font { family: feed.textFamily; pixelSize: 13; weight: Font.DemiBold }
        color: "white"
    }

    // ---- Now Playing, above the account
    Card {
        id: nowPlaying
        objectName: "lockNowPlaying"
        visible: feed.player !== null
        anchors.horizontalCenter: parent.horizontalCenter
        y: feed.height - 263 - (visible ? height : 0)
        height: 68 + (progress.visible ? 26 : 0)
        readonly property real controlsMiddle: 34
        Rectangle {
            id: art
            x: 10; y: nowPlaying.controlsMiddle - height / 2
            width: 48; height: 48; radius: 8
            color: cover.status === Image.Ready ? "transparent" : Qt.rgba(0.5, 0.5, 0.5, 0.35)   // the picture brings its round corners
            Glyph { anchors.centerIn: parent; kind: "note"; size: 20; visible: cover.status !== Image.Ready }
            Image {
                id: cover
                anchors.fill: parent
                source: feed.player ? feed.picture(feed.player.art) : ""
                sourceSize: Qt.size(96, 96)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
        }
        Column {
            anchors { left: art.right; leftMargin: 10; right: controls.left; rightMargin: 8 }
            y: nowPlaying.controlsMiddle - height / 2
            spacing: 1
            Label { width: parent.width; horizontalAlignment: Text.AlignLeft; text: feed.player ? feed.text(feed.player.title) : ""; font.weight: Font.DemiBold }
            Label { width: parent.width; horizontalAlignment: Text.AlignLeft; text: feed.player ? feed.text(feed.player.artist) : ""; visible: text !== ""; color: feed.ink2 }
        }
        Row {
            id: controls
            anchors { right: parent.right; rightMargin: 12 }
            y: nowPlaying.controlsMiddle - height / 2
            spacing: 4
            Transport { kind: "previous"; enabled: !!feed.player && feed.player.previous === true }
            Transport { kind: feed.player && feed.player.playing ? "pause" : "play"; command: "playpause"; objectName: "lockPlayPause"; enabled: !!feed.player && feed.player.toggle !== false }
            Transport { kind: "next"; enabled: !!feed.player && feed.player.next === true }
        }
        Item {   // elapsed, bar, remaining; not without a length (live streams)
            id: progress
            objectName: "lockProgress"
            readonly property real length: feed.player ? feed.number(feed.player.length) : 0
            readonly property real told: feed.player ? feed.number(feed.player.position)
                + (feed.player.playing === true ? Math.max(0, feed.now.getTime() - feed.number(feed.player.at)) / 1000 : 0) : 0
            property real held: -1       // seconds, while the bar is held
            property real asked: -1      // sought, and the feed hasn't followed yet
            readonly property real at: Math.max(0, Math.min(length, held >= 0 ? held : asked >= 0 ? asked : told))
            Connections { target: feed; function onPlayerChanged() { progress.asked = -1 } }
            visible: length > 0
            anchors { left: parent.left; leftMargin: 12; right: parent.right; rightMargin: 12; bottom: parent.bottom; bottomMargin: 8 }
            height: 18
            Label { id: elapsed; anchors.verticalCenter: parent.verticalCenter; width: 38; text: feed.clock(progress.at); font.pixelSize: 11; color: feed.ink2 }
            Label { id: left; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 42; horizontalAlignment: Text.AlignRight
                    text: "-" + feed.clock(Math.floor(progress.length) - Math.floor(progress.at)); font.pixelSize: 11; color: feed.ink2 }
            Rectangle {
                id: bar
                anchors { left: elapsed.right; right: left.left; verticalCenter: parent.verticalCenter }
                height: 4; radius: 2
                color: Qt.rgba(feed.ink.r, feed.ink.g, feed.ink.b, 0.25)
                Rectangle { width: progress.length > 0 ? parent.width * progress.at / progress.length : 0; height: 4; radius: 2; color: feed.ink }
            }
            MouseArea {
                objectName: "lockSeek"
                anchors { left: bar.left; right: bar.right; top: parent.top; bottom: parent.bottom }
                enabled: !!feed.player && feed.player.seek === true
                function to(x) { return Math.max(0, Math.min(1, x / width)) * progress.length }
                onPressed: (e) => progress.held = to(e.x)
                onPositionChanged: (e) => { if (pressed) progress.held = to(e.x) }
                onCanceled: progress.held = -1
                onReleased: { const t = progress.held; progress.held = -1; if (t >= 0) { progress.asked = t; feed.send("seek:" + t.toFixed(1)) } }
            }
        }
    }
    component Transport: Item {
        id: button
        property string kind
        property string command: kind
        width: 30; height: 30
        opacity: enabled ? (press.pressed ? 0.6 : 1) : 0.35
        Glyph { anchors.centerIn: parent; kind: button.kind; size: button.command === "playpause" ? 18 : 16 }
        MouseArea { id: press; anchors.fill: parent; onClicked: feed.send(button.command) }
    }
    component Glyph: Canvas {
        id: g
        property string kind
        property real size: 16
        width: size; height: size
        onKindChanged: requestPaint()
        property color ink: feed.ink
        onInkChanged: requestPaint()
        onPaint: {
            const c = getContext("2d"), s = size
            c.reset()
            c.fillStyle = ink
            const tri = (x0, x1) => { c.beginPath(); c.moveTo(x0 * s, 0.14 * s); c.lineTo(x1 * s, 0.5 * s); c.lineTo(x0 * s, 0.86 * s); c.closePath(); c.fill() }
            if (kind === "play") tri(0.2, 0.92)
            else if (kind === "pause") { c.fillRect(0.2 * s, 0.14 * s, 0.2 * s, 0.72 * s); c.fillRect(0.6 * s, 0.14 * s, 0.2 * s, 0.72 * s) }
            else if (kind === "next") { tri(0, 0.5); tri(0.5, 1) }
            else if (kind === "previous") { tri(0.5, 0); tri(1, 0.5) }
            else if (kind === "note") {
                c.beginPath(); c.ellipse(0.12 * s, 0.68 * s, 0.32 * s, 0.24 * s); c.fill()
                c.fillRect(0.37 * s, 0.1 * s, 0.08 * s, 0.7 * s)
                c.beginPath(); c.moveTo(0.37 * s, 0.1 * s); c.lineTo(0.85 * s, 0.26 * s); c.lineTo(0.85 * s, 0.42 * s); c.lineTo(0.37 * s, 0.26 * s); c.closePath(); c.fill()
            }
        }
    }
}
