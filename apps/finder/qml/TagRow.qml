import QtQuick
import ShelfKit

// Get Info's tags: a ring of each colour, filled and ticked when it is on (xattr user.xdg.tags)
Row {
    id: tr
    property var tags: []
    signal picked(string tag, bool on)
    height: 28; spacing: 8
    Repeater {
        model: [["Red", Tokens.finderTagRed], ["Orange", Tokens.finderTagOrange], ["Yellow", Tokens.finderTagYellow],
                ["Green", Tokens.finderTagGreen], ["Blue", Tokens.finderTagBlue], ["Purple", Tokens.finderTagPurple],
                ["Gray", Tokens.finderTagGray]]
        Rectangle {
            required property var modelData
            readonly property bool on: tr.tags.indexOf(modelData[0]) >= 0
            anchors.verticalCenter: parent.verticalCenter
            width: Tokens.finderTagDot + 6; height: width; radius: width / 2
            color: on ? modelData[1] : "transparent"
            border.width: 2; border.color: modelData[1]
            Accessible.role: Accessible.CheckBox; Accessible.name: modelData[0]; Accessible.checked: on
            SFSymbol { visible: parent.on; anchors.centerIn: parent; name: "checkmark"; pointSize: 7; color: "white" }
            TapHandler { onTapped: tr.picked(parent.modelData[0], !parent.on) }
        }
    }
}
