import QtQuick
import ShelfKit

// The bottom-left modifier keys of a keyboard; the key that acts as Command is lit in the accent colour and
// carries a small ⌘. keys: [{ t: legend, w: relative width, cmd: bool }]
Rectangle {
    id: art
    property var keys: []
    radius: 9
    color: Tokens.dark ? "#3A3A3C" : "#E5E5EA"
    border.width: 1
    border.color: Qt.rgba(0, 0, 0, 0.1)
    readonly property real pad: 9
    readonly property real gap: 6
    readonly property real unit: (width - 2 * pad - gap * (keys.length - 1)) / keys.reduce((s, k) => s + k.w, 0)
    Row {
        x: art.pad; y: art.pad
        spacing: art.gap
        Repeater {
            model: art.keys
            Rectangle {
                id: key
                required property var modelData
                width: art.unit * modelData.w
                height: art.height - 2 * art.pad
                radius: 6
                color: modelData.cmd ? Tokens.accent : (Tokens.dark ? "#1C1C1E" : "white")
                border.width: modelData.cmd ? 0 : 1
                border.color: Qt.rgba(0, 0, 0, 0.12)
                Text {
                    visible: key.modelData.cmd
                    anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 6
                    text: "⌘"
                    font: Tokens.symbolFont
                    color: "white"
                }
                Text {
                    anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 6
                    text: key.modelData.t
                    font: Tokens.subheadlineStyleFont
                    color: key.modelData.cmd ? "white" : Tokens.labelSecondary
                }
            }
        }
    }
}
