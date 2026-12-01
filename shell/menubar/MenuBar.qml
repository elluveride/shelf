import QtQuick
import QtQuick.Window
import ShelfKit

// Menu bar (IDEA.md 5.1). M0 placeholder: glass band, logo, bold app name, clock.
// Global menu (appmenu/DBusMenu), status items and Control Center arrive in M1.
Window {
    id: bar
    width: screen ? screen.width : 1280
    height: Tokens.menuBarHeight
    color: "transparent"
    flags: Qt.FramelessWindowHint
    title: "shelf-menubar"
    visible: false

    Component.onCompleted: {
        LayerShell.configure(bar, "shelf-menubar", ["top", "left", "right"], height, "top", false)
        visible = true
    }

    Glass {
        anchors.fill: parent
        radius: 0
    }

    Row {
        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
        spacing: 18

        Item {
            width: 14; height: 16
            anchors.verticalCenter: parent.verticalCenter
            Image {
                id: logo
                anchors.fill: parent
                source: AssetPaths.branding("apple-logo")
                fillMode: Image.PreserveAspectFit
                visible: status === Image.Ready
            }
            // FOSS placeholder until the asset pack supplies the logo
            Rectangle {
                visible: !logo.visible
                anchors.centerIn: parent
                width: 12; height: 12; radius: 6
                color: Tokens.labelPrimary
            }
        }
        Text { text: "Finder"; font: Tokens.appMenuFont; color: Tokens.labelPrimary }
        Repeater {
            model: ["File", "Edit", "View", "Go", "Window", "Help"]
            Text { required property string modelData; text: modelData; font: Tokens.bodyFont; color: Tokens.labelPrimary }
        }
    }

    Text {
        id: clock
        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
        // "Mon Nov 30  5:48 PM" (two spaces before the time, as on macOS)
        function refresh() {
            const d = new Date()
            text = Qt.formatDateTime(d, "ddd MMM d") + "  " + Qt.formatTime(d, "h:mm AP")
        }
        Timer { interval: 1000; running: true; repeat: true; triggeredOnStart: true; onTriggered: clock.refresh() }
    }
}
