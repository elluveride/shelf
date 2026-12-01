import QtQuick
import QtQml
import QtQuick.Window
import ShelfKit

// Root of shelf-shell. Instantiates per-screen surfaces and follows hotplug.
QtObject {
    id: shell

    // --demo: a Control Center-sized popover surface to exercise glass radius (16) and the edge lens.
    property Instantiator demoPanel: Instantiator {
        active: shellDemo
        model: 1
        delegate: Window {
            id: panel
            width: Tokens.controlCenterWidth
            height: 360
            color: "transparent"
            visible: false
            title: "shelf-popover"
            Component.onCompleted: {
                LayerShell.configure(panel, "shelf-popover", ["top", "right"], -1, "top", false)
                visible = true
            }
            Glass { anchors.fill: parent; radius: Tokens.popoverRadius }
            Column {
                anchors { left: parent.left; top: parent.top; margins: 16 }
                spacing: 6
                Text { text: "Control Center"; font: Tokens.emphasizedFont; color: Tokens.labelPrimary }
                Text { text: "glass test surface (--demo)"; font: Tokens.captionFont; color: Tokens.labelSecondary }
            }
        }
    }

    property Instantiator menuBars: Instantiator {
        model: Qt.application.screens
        delegate: MenuBar {
            required property var modelData
            screen: modelData
        }
    }
}
