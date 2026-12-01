import QtQuick
import ShelfKit

WidgetCard {
    id: cal
    property date today: new Date()
    Timer { interval: 60000; running: true; repeat: true; onTriggered: cal.today = new Date() }
    readonly property var cells: {
        const y = today.getFullYear(), m = today.getMonth()
        const first = new Date(y, m, 1).getDay(), days = new Date(y, m + 1, 0).getDate()
        const out = []
        for (let i = 0; i < first; ++i) out.push(0)
        for (let d = 1; d <= days; ++d) out.push(d)
        return out
    }
    Column {
        anchors.fill: parent
        spacing: 3
        Text {
            text: Qt.formatDate(cal.today, "MMMM").toUpperCase()
            font: Tokens.caption2StyleEmphasizedFont
            color: Qt.rgba(1, 1, 1, 0.92)
        }
        Grid {
            columns: 7
            columnSpacing: 0
            rowSpacing: 0
            Repeater {
                model: ["S", "M", "T", "W", "T", "F", "S"]
                Text {
                    required property string modelData
                    width: 16.1; height: 13
                    horizontalAlignment: Text.AlignHCenter
                    text: modelData
                    font: Tokens.caption2StyleEmphasizedFont
                    color: Qt.rgba(1, 1, 1, 0.6)
                }
            }
            Repeater {
                model: cal.cells
                Item {
                    required property int modelData
                    width: 16.1; height: 14.5
                    readonly property bool isToday: modelData === cal.today.getDate()
                    Rectangle {
                        anchors.centerIn: parent
                        width: 14; height: 14; radius: 7
                        color: "#ff453a"
                        visible: parent.isToday
                    }
                    Text {
                        anchors.centerIn: parent
                        text: parent.modelData > 0 ? parent.modelData : ""
                        font: Tokens.caption2StyleEmphasizedFont
                        color: "white"
                    }
                }
            }
        }
    }
}
