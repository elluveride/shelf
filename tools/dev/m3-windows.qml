import QtQuick
import QtQuick.Window

// M3 test windows (tools/dev/m3-test.sh): M3_WINDOWS="title:color:x:y:w:h;..." opens one plain window per entry.
// Run a copy of the qml binary named after the app (app_id = executable name) to get several "apps".
QtObject {
    id: root
    readonly property var specs: (Qt.application.arguments.length > 0 ? String(Qt.application.arguments[Qt.application.arguments.length - 1]) : "")
                                 .split(";").filter((s) => s.indexOf(":") > 0)
    property Instantiator wins: Instantiator {
        model: root.specs
        delegate: Window {
            required property var modelData
            readonly property var f: String(modelData).split(":")
            title: f[0]
            color: f[1]
            x: Number(f[2]); y: Number(f[3])
            width: Number(f[4]); height: Number(f[5])
            visible: true
            Text { anchors.centerIn: parent; text: parent.title; font.pixelSize: 48; color: "white" }
            Rectangle { x: 0; y: 0; width: 60; height: 60; color: "white" }   // corner marker for position checks
        }
    }
}
