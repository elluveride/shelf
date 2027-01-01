import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfPhone

// The phone as a camera: while this window is open, programs that ask PipeWire for cameras find it. Here is what they get.
Window {
    id: win
    objectName: "cameraWindow"
    readonly property int tall: Tokens.phoneAppHeaderHeight + picture.height + controls.height + 2 * Tokens.phoneAppMargin
    width: Tokens.phoneAppWindowWidth; height: tall
    minimumWidth: Tokens.phoneAppWindowWidth; maximumWidth: Tokens.phoneAppWindowWidth; minimumHeight: tall; maximumHeight: tall
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: true
    title: qsTr("Phone Camera")
    Look {}
    readonly property bool can: Phone.able.includes("camera")
    function begin() { if (can && !camera.showing && !camera.waiting) camera.start() }
    onCanChanged: begin()
    Component.onCompleted: begin()
    Shortcut { sequences: [StandardKey.Close, "Ctrl+Q", "Meta+Q", "Meta+W"]; onActivated: win.close() }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.windowRadius
        color: Tokens.phoneAppContent
        Item {
            width: parent.width; height: Tokens.phoneAppHeaderHeight
            WindowDragArea { anchors.fill: parent; window: win }
            TrafficLights {
                x: Tokens.settingsTrafficCenter - Tokens.trafficLightFirstCenterX
                y: Tokens.settingsTrafficCenter - Tokens.trafficLightDiameter / 2
                active: win.active
                zoomEnabled: false
                onCloseClicked: win.close()
                onMinimizeClicked: win.showMinimized()
            }
            Text { anchors.centerIn: parent; text: win.title; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
        }
        Rectangle {
            id: picture
            x: Tokens.phoneAppMargin; y: Tokens.phoneAppHeaderHeight
            width: Tokens.phoneAppWindowWidth - 2 * x; height: Math.round(width * 9 / 16)
            radius: Tokens.phoneAppQrRadius
            color: "black"
            RoundedClip {
                anchors.fill: parent
                radius: picture.radius
                PhoneScreen {
                    id: camera
                    objectName: "phoneCamera"
                    what: "camera"
                    side: "back"
                    cameraName: qsTr("%1 Camera").arg(Phone.state.name || qsTr("Phone"))
                    readonly property real ratio: size.width > 0 ? size.width / size.height : 16 / 9
                    anchors.centerIn: parent
                    width: Math.min(parent.width, parent.height * ratio); height: width / ratio
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Picture of the phone's camera")
                }
            }
            Text {
                objectName: "cameraWords"
                Accessible.role: Accessible.StaticText; Accessible.name: text
                visible: !camera.showing
                anchors { left: parent.left; right: parent.right; margins: Tokens.phoneAppMargin; verticalCenter: parent.verticalCenter }
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                font: Tokens.headlineStyleFont; color: "white"
                text: camera.waiting ? qsTr("Allow it on your phone") : !Phone.state.connected ? qsTr("Your phone isn't connected") : !win.can ? qsTr("Switch on Camera in the app Phone here, and in the app Shelf on the phone")
                      : camera.why === "pipewire" ? qsTr("PipeWire doesn't run, so there is no camera for other apps") : camera.why !== "" ? qsTr("The phone's camera has stopped") : qsTr("Connecting…")
            }
        }
        Column {
            id: controls
            anchors { top: picture.bottom; topMargin: Tokens.phoneAppGap; left: parent.left; leftMargin: Tokens.phoneAppMargin }
            width: picture.width
            spacing: Tokens.phoneAppGap
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Tokens.phoneAppHeroGap
                PushButton {
                    objectName: "otherCamera"
                    capsule: true; enabled: camera.showing
                    text: camera.side === "back" ? qsTr("Use the Front Camera") : qsTr("Use the Back Camera")
                    Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                    onClicked: { camera.side = camera.side === "back" ? "front" : "back"; camera.stop(); camera.start() }
                }
                PushButton {
                    visible: win.can && !camera.showing && !camera.waiting
                    capsule: true; primary: true
                    text: qsTr("Try Again")
                    Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
                    onClicked: camera.start()
                }
            }
            Text {
                objectName: "cameraNote"
                Accessible.role: Accessible.StaticText; Accessible.name: text
                width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                text: camera.used ? qsTr("An app is using this camera. Closing this window ends it.") : qsTr("Choose “%1” in an app that uses PipeWire cameras. Apps that only know built-in and USB cameras don't see it.").arg(camera.cameraName)
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
            }
        }
    }
}
