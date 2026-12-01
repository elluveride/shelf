import QtQuick
import QtQml
import ShelfKit

// Root of shelf-shell. Instantiates per-screen surfaces and follows hotplug.
QtObject {
    id: shell

    property Instantiator menuBars: Instantiator {
        model: Qt.application.screens
        delegate: MenuBar {
            required property var modelData
            screen: modelData
        }
    }
}
