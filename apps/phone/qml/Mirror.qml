import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfPhone

// The phone's screen in a window (27-Golden-Gate-iPhone-Mirroring.png). Somebody allows it on the phone each time; without the phone's
// permission for control it is for looking only, and says so.
Window {
    id: win
    objectName: "mirrorWindow"
    property real zoom: 1
    readonly property size picture: screen.size.width > 0 ? screen.size : Qt.size(1080, 2340)
    readonly property real scale: Math.min(Tokens.mirrorLongSide * zoom, Screen.desktopAvailableHeight * 0.9 - Tokens.mirrorBarHeight - Tokens.mirrorInset) / Math.max(picture.width, picture.height)
    readonly property int wide: Math.round(picture.width * scale) + 2 * Tokens.mirrorInset
    readonly property int tall: Math.round(picture.height * scale) + Tokens.mirrorBarHeight + Tokens.mirrorInset
    width: wide; height: tall
    minimumWidth: wide; maximumWidth: wide; minimumHeight: tall; maximumHeight: tall
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: Phone.state.name || qsTr("Phone")
    Look {}
    readonly property bool can: Phone.able.includes("screen")
    readonly property bool control: Phone.able.includes("screen") && Phone.able.includes("screen.control")
    function begin() { if (can && !screen.showing && !screen.waiting) screen.start() }
    onCanChanged: begin()
    Component.onCompleted: begin()

    function zoomBy(d) { zoom = Math.max(Tokens.mirrorZoomMin, Math.min(Tokens.mirrorZoomMax, zoom + d)) }
    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }
    Shortcut { sequences: [StandardKey.ZoomIn, "Meta++", "Meta+="]; onActivated: win.zoomBy(Tokens.mirrorZoomStep) }
    Shortcut { sequences: [StandardKey.ZoomOut, "Meta+-"]; onActivated: win.zoomBy(-Tokens.mirrorZoomStep) }
    Shortcut { sequences: ["Ctrl+0", "Meta+0"]; onActivated: win.zoom = 1 }
    Shortcut { sequences: ["Ctrl+1", "Meta+1"]; onActivated: screen.press("home") }
    Shortcut { sequences: ["Ctrl+2", "Meta+2"]; onActivated: screen.press("recents") }

    Rectangle {
        id: frame
        anchors.fill: parent
        color: Tokens.mirrorFrame
        topLeftRadius: Tokens.mirrorWindowRadius; topRightRadius: Tokens.mirrorWindowRadius
        bottomLeftRadius: Tokens.mirrorScreenRadius + Tokens.mirrorInset; bottomRightRadius: bottomLeftRadius

        WindowDragArea { width: parent.width; height: Tokens.mirrorBarHeight; window: win }
        TrafficLights {
            x: Tokens.mirrorLightX - Tokens.trafficLightFirstCenterX
            y: (Tokens.mirrorBarHeight - Tokens.trafficLightDiameter) / 2
            active: win.active
            zoomEnabled: false
            onCloseClicked: win.close()
            onMinimizeClicked: win.showMinimized()
        }
        Repeater {
            model: [{ key: "back", symbol: "chevron.left", name: qsTr("Back") }, { key: "home", symbol: "circle.grid.3x3.fill", name: qsTr("Home Screen") }, { key: "recents", symbol: "square.on.square", name: qsTr("Open Apps") }]
            Item {
                id: key
                required property var modelData
                required property int index
                objectName: "key-" + modelData.key
                visible: win.control && screen.showing
                width: Tokens.mirrorGlyphPitch; height: Tokens.mirrorBarHeight
                x: frame.width - Tokens.mirrorGlyphRight - (2 - index) * Tokens.mirrorGlyphPitch - width / 2
                activeFocusOnTab: visible
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name
                Accessible.onPressAction: screen.press(modelData.key)
                Keys.onSpacePressed: screen.press(modelData.key)
                SFSymbol { anchors.centerIn: parent; name: key.modelData.symbol; pointSize: Tokens.mirrorGlyph; color: Tokens.mirrorGlyphInk; opacity: tap.pressed ? 0.5 : 1 }
                FocusRing { target: key; targetRadius: height / 4 }
                MouseArea { id: tap; anchors.fill: parent; onClicked: screen.press(key.modelData.key) }
            }
        }

        Rectangle {
            id: glass
            x: Tokens.mirrorInset; y: Tokens.mirrorBarHeight
            width: frame.width - 2 * x; height: frame.height - y - Tokens.mirrorInset
            radius: Tokens.mirrorScreenRadius
            color: "black"
            RoundedClip {
                anchors.fill: parent
                radius: Tokens.mirrorScreenRadius
                PhoneScreen {
                    id: screen
                    objectName: "phoneScreen"
                    anchors.fill: parent
                    control: win.control
                    focus: true
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Screen of “%1”").arg(Phone.state.name || "")
                }
            }
            Column {
                objectName: "mirrorWords"
                visible: !screen.showing
                anchors { left: parent.left; right: parent.right; margins: Tokens.mirrorScreenRadius / 2; verticalCenter: parent.verticalCenter }
                spacing: Tokens.phoneAppGap
                SFSymbol { anchors.horizontalCenter: parent.horizontalCenter; name: "iphone"; pointSize: Tokens.phoneAppHeroIcon / 1.5; color: "white" }
                Text {
                    objectName: "mirrorTitle"
                    Accessible.role: Accessible.StaticText; Accessible.name: text
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    font: Tokens.title3StyleEmphasizedFont; color: "white"
                    text: screen.waiting ? qsTr("Allow It on Your Phone") : !Phone.on ? qsTr("Phone Is Switched Off") : !Phone.state.connected ? qsTr("Your Phone Isn't Connected") : !win.can ? qsTr("The Screen Isn't Shared")
                          : screen.why === "locked" ? qsTr("The Phone Was Locked") : screen.why === "refused" ? qsTr("Not Allowed on the Phone") : screen.why === "stopped" ? qsTr("Ended on the Phone")
                          : screen.why !== "" ? qsTr("The Screen Can't Be Shown") : qsTr("Connecting…")
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    font: Tokens.subheadlineStyleFont; color: Tokens.settingsLabelOnAccent
                    opacity: 0.7
                    text: screen.waiting ? qsTr("Android asks there each time. Codes and passwords stay black.") : Phone.state.connected && !win.can ? qsTr("Switch it on in the app Phone here, and in the app Shelf on the phone.") : ""
                }
                PushButton {
                    objectName: "mirrorAgain"
                    visible: win.can && !screen.waiting
                    anchors.horizontalCenter: parent.horizontalCenter
                    capsule: true; primary: true
                    text: qsTr("Try Again")
                    Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                    onClicked: screen.start()
                }
            }
        }
        // what to expect of a screen that only shows
        Rectangle {
            id: note
            property bool shown: false
            visible: opacity > 0
            opacity: shown ? 1 : 0
            Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeInOut" } }
            anchors { horizontalCenter: parent.horizontalCenter; bottom: glass.bottom; bottomMargin: Tokens.mirrorScreenRadius }
            width: noteText.implicitWidth + 2 * Tokens.phoneAppGap; height: noteText.implicitHeight + Tokens.phoneAppGap
            radius: height / 2
            color: Tokens.mirrorFrame
            Text { id: noteText; objectName: "lookOnly"; Accessible.role: Accessible.StaticText; Accessible.name: text; anchors.centerIn: parent; text: qsTr("For looking only: control is off on the phone"); font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary }
            Connections { target: screen; function onStateChanged() { note.shown = screen.showing && !win.control; if (note.shown) noteTime.restart() } }
            Timer { id: noteTime; interval: 5000; onTriggered: note.shown = false }
        }
    }
}
