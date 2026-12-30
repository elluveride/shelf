import QtQuick

// The wallpaper screen saver's picture: the wallpaper in a slow drift, with the lock screen's large clock. Plain QtQuick,
// because it runs in the lock screen's process (LockSaver.qml); System Settings shows the same file as its preview.
//  - It starts as the desktop's wallpaper exactly (scale 1) and never shows an edge: the drift stays inside what the
//    enlargement hides.
//  - Each step waits for the frame before it (frameSwapped), at least stepMs: 30 redraws a second at most, and none at all
//    once the display is off, because no frame comes back then.
Item {
    id: root
    property url light                    // the picture by day
    property url dark                     // and by night; the same one = no change over the day
    property bool playing: true
    property bool still: false            // Reduce Motion
    property bool blank: false            // a display that stays black
    property bool clockVisible: true
    property string clockWeight: "light"
    property date now: new Date()
    readonly property bool ready: blank || day.status === Image.Ready
    readonly property bool failed: !blank && day.status === Image.Error
    readonly property bool changes: !blank && light.toString() !== dark.toString()
    readonly property bool moving: playing && !still && !blank && visible && ready
    clip: true

    // design/tokens.json metrics.screenSaver (tools/tests/test_screensaver.py fails when they drift apart)
    readonly property int stepMs: 34
    readonly property real zoom: 0.14
    readonly property real zoomSeconds: 150
    readonly property real driftSeconds: 97

    property real t: 0                    // seconds of movement so far
    property real last: 0
    readonly property real grow: zoom * (1 - Math.cos(2 * Math.PI * t / zoomSeconds)) / 2
    function step() {
        const ms = Date.now()
        t += Math.max(0, Math.min(0.1, (ms - last) / 1000))   // carries on after a pause instead of jumping
        last = ms
    }
    Timer { id: pace; interval: root.stepMs; onTriggered: if (root.moving) root.step() }
    onMovingChanged: if (moving) { last = Date.now(); pace.restart() }
    Connections {
        target: root.moving ? root.Window.window : null
        ignoreUnknownSignals: true
        function onFrameSwapped() { if (!pace.running) pace.start() }
    }

    // 0 = day, 1 = night: Shelf's automatic appearance changes at 7:00 and 19:00, the picture in the hour around them
    function nightAt(date) {
        const h = date.getHours() + date.getMinutes() / 60
        return h < 12 ? Math.max(0, Math.min(1, 7.5 - h)) : Math.max(0, Math.min(1, h - 18.5))
    }
    Timer {
        interval: Math.max(1000, 60020 - root.now.getSeconds() * 1000 - root.now.getMilliseconds())
        running: root.playing && root.visible && !root.blank
        repeat: true
        onTriggered: root.now = new Date()
        onRunningChanged: if (running) root.now = new Date()
    }

    Rectangle { anchors.fill: parent; color: "black" }
    Item {
        id: frame
        visible: !root.blank
        width: root.width; height: root.height
        scale: 1 + root.grow
        x: root.grow / 2 * width * 0.8 * Math.sin(2 * Math.PI * root.t / root.driftSeconds)
        y: root.grow / 2 * height * 0.8 * Math.sin(2 * Math.PI * root.t / (root.driftSeconds * 0.73))
        // size, fill mode and address as in LoginScreen.qml: Qt then keeps one decoded picture for both
        component Picture: Image {
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize: Qt.size(width, height)
        }
        Picture { id: day; source: root.blank ? "" : root.light }
        Loader {
            anchors.fill: parent
            active: root.changes
            opacity: root.nightAt(root.now)
            sourceComponent: Picture { source: root.dark }
        }
    }

    // the lock screen's clock (LoginScreen.qml), so it stays where it is when the saver ends
    property string chosenFont: ""
    readonly property bool ownFont: chosenFont !== "" && Qt.fontFamilies().indexOf(chosenFont) >= 0
    readonly property string family: ownFont ? chosenFont : Qt.fontFamilies().indexOf("SF Pro Display") >= 0 ? "SF Pro Display" : Qt.fontFamilies().indexOf("Inter") >= 0 ? "Inter" : "sans-serif"
    readonly property int clockFontWeight: clockWeight === "regular" ? Font.Normal
        : clockWeight === "medium" ? Font.Medium
        : clockWeight === "semibold" ? Font.DemiBold
        : clockWeight === "bold" ? Font.Bold : Font.Light
    Item {
        anchors.fill: parent
        visible: root.clockVisible && !root.blank
        Text {
            objectName: "saverDate"
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.height * 0.1205 - baselineOffset
            text: Qt.formatDate(root.now, "ddd MMM d")
            font { family: root.family; pixelSize: Math.max(1, Math.round(root.height * 0.0275)); weight: Font.DemiBold }
            color: Qt.rgba(1, 1, 1, 0.62)
        }
        Item {
            id: digits
            anchors.horizontalCenter: parent.horizontalCenter
            readonly property real px: Math.max(1, Math.round(root.height * 0.1455))
            width: face.implicitWidth; height: face.implicitHeight
            y: root.height * 0.2406 - face.baselineOffset
            GlassText { x: 1.2; y: 1.6; color: Qt.rgba(0, 0, 0, 0.16) }
            GlassText { x: -0.9; y: -1.0; color: Qt.rgba(1, 1, 1, 0.62) }
            GlassText { id: face; objectName: "saverTime"; color: Qt.rgba(1, 1, 1, 0.40) }
        }
        component GlassText: Text {
            text: { const h = root.now.getHours() % 12 || 12; return h + ":" + ("0" + root.now.getMinutes()).slice(-2) }
            font { family: root.family; pixelSize: digits.px; weight: root.clockFontWeight; letterSpacing: root.ownFont ? 0 : -1 }
        }
    }
}
