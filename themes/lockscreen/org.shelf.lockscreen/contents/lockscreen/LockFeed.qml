import QtQuick
import QtCore

// Now Playing and notifications on the lock screen (IDEA.md 5.9). Decoration only: LockScreen.qml loads it after the
// password UI is up, through a Loader, and unlocking works the same without it. It never takes keyboard focus.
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
    readonly property string textFamily: Qt.fontFamilies().indexOf("SF Pro Text") >= 0 ? "SF Pro Text" : "sans-serif"
    readonly property color ink: dark ? "white" : "black"
    readonly property color ink2: dark ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(0, 0, 0, 0.55)
    property string raw: ""
    property date now: new Date()

    Settings { id: source; category: "Lock"; location: feed.directory + "/feed.ini" }
    Settings { id: commands; category: "Lock"; location: feed.directory + "/command.ini" }
    function send(what) { commands.setValue("command", Date.now() + ":" + what); commands.sync() }

    function text(v) { return typeof v === "string" ? v : "" }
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

    // ---- Now Playing, above the account
    Card {
        id: nowPlaying
        objectName: "lockNowPlaying"
        visible: feed.player !== null
        anchors.horizontalCenter: parent.horizontalCenter
        y: feed.height - 263 - (visible ? height : 0)
        height: 68
        Rectangle {
            id: art
            x: 10; anchors.verticalCenter: parent.verticalCenter
            width: 48; height: 48; radius: 8
            color: Qt.rgba(0.5, 0.5, 0.5, 0.35)
            clip: true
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
            anchors { left: art.right; leftMargin: 10; right: controls.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            spacing: 1
            Label { width: parent.width; text: feed.player ? feed.text(feed.player.title) : ""; font.weight: Font.DemiBold }
            Label { width: parent.width; text: feed.player ? feed.text(feed.player.artist) : ""; visible: text !== ""; color: feed.ink2 }
        }
        Row {
            id: controls
            anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 4
            Transport { kind: "previous"; enabled: !!feed.player && feed.player.previous === true }
            Transport { kind: feed.player && feed.player.playing ? "pause" : "play"; command: "playpause"; objectName: "lockPlayPause" }
            Transport { kind: "next"; enabled: !!feed.player && feed.player.next === true }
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
