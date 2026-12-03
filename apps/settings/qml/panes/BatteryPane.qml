import QtQuick
import ShelfKit
import ShelfSettings

// Battery (laptops only): the charge shows in the menu bar; power settings are disabled until Shelf manages them.
StaticPane {
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    sections: [
        { rows: [
            { label: qsTr("Low Power Mode"), kind: "popup", value: qsTr("Never") },
            { label: qsTr("Battery Health"), kind: "popup", value: qsTr("Normal") } ] }
    ]
}
