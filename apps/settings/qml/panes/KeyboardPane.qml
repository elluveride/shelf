import QtQuick
import ShelfKit
import ShelfSettings

// Keyboard: key repeat and layouts belong to KWin's input settings; Shelf doesn't edit them yet (disabled).
StaticPane {
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    note: qsTr("Cmd is the physical Alt key, remapped by keyd.")
    sections: [
        { rows: [
            { label: qsTr("Key repeat rate"), kind: "popup", value: qsTr("Fast") },
            { label: qsTr("Delay until repeat"), kind: "popup", value: qsTr("Short") },
            { label: qsTr("Adjust keyboard brightness in low light"), kind: "switch", on: false },
            { label: qsTr("Press Globe key to"), kind: "popup", value: qsTr("Show Emoji & Symbols") } ] },
        { header: qsTr("Text Input"), rows: [
            { label: qsTr("Input Sources"), kind: "popup", value: qsTr("Edit…") } ] }
    ]
}
