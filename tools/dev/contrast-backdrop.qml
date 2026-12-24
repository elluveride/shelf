import QtQuick
import QtQuick.Window

// What lies behind the glass in tools/dev/text-contrast.py: white, black, or busy (a page of text beside blocks of black, white
// and full colours). The last argument says which.
Window {
    id: w
    readonly property string kind: Qt.application.arguments[Qt.application.arguments.length - 1]
    title: "contrast backdrop"
    visible: true
    visibility: Window.Maximized
    flags: Qt.FramelessWindowHint
    color: kind === "black" ? "black" : "white"
    Grid {
        visible: w.kind === "busy"
        columns: Math.ceil(w.width / 60)
        Repeater {
            model: parent.columns * Math.ceil(w.height / 60)
            Rectangle {
                id: cell
                required property int index
                readonly property int n: (index * 7 + Math.floor(index / 24) * 3) % 8
                width: 60; height: 60
                color: ["white", "black", "white", "#ffd400", "black", "#0040ff", "white", "#e00020"][n]
                Text { anchors.fill: parent; visible: cell.n % 2 === 0; text: "The quick brown fox jumps over the lazy dog again"; wrapMode: Text.Wrap; font.pixelSize: 11; clip: true; color: cell.n === 4 ? "white" : "black" }
            }
        }
    }
}
