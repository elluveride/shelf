import QtQuick
import ShelfKit
import ShelfShell

// Calendar widget content. small: the month (ref 15); medium: today's weekday + date beside the month;
// large: the month with bigger rows. Shelf reads no calendar events, so none are shown.
Item {
    id: cal
    property string size: "small"
    property QtObject look   // WidgetCard's colours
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
    readonly property bool big: size === "large"

    Column {   // medium: weekday + big date on the left
        visible: cal.size === "medium"
        width: parent.width * 0.42
        spacing: 0
        Text {
            text: Qt.formatDate(cal.today, "dddd").toUpperCase()
            font: Tokens.caption2StyleEmphasizedFont
            color: cal.look.accent
        }
        Text {
            text: cal.today.getDate()
            font.family: Tokens.fontFamilyDisplay
            font.pixelSize: 44
            font.weight: Font.Light
            color: cal.look.ink
        }
    }

    Column {
        id: month
        anchors.right: parent.right
        width: cal.size === "medium" ? parent.width * 0.55 : parent.width
        height: parent.height
        spacing: cal.big ? 8 : 3
        Text {
            text: cal.big ? Qt.formatDate(cal.today, "MMMM yyyy") : Qt.formatDate(cal.today, "MMMM").toUpperCase()
            font: cal.big ? Tokens.title3StyleEmphasizedFont : Tokens.caption2StyleEmphasizedFont
            color: cal.big ? cal.look.ink : cal.look.accent
        }
        Grid {
            id: grid
            columns: 7
            readonly property real cellW: month.width / 7
            readonly property real cellH: (month.height - y) / 7
            Repeater {
                model: ["S", "M", "T", "W", "T", "F", "S"]
                Text {
                    required property string modelData
                    width: grid.cellW; height: grid.cellH
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    text: modelData
                    font: cal.big ? Tokens.subheadlineStyleEmphasizedFont : Tokens.caption2StyleEmphasizedFont
                    color: cal.look.dimmed ? cal.look.inkSecondary : cal.look.ink
                }
            }
            Repeater {
                model: cal.cells
                Item {
                    required property int modelData
                    required property int index
                    width: grid.cellW; height: grid.cellH
                    readonly property bool isToday: modelData === cal.today.getDate()
                    Rectangle {
                        anchors.centerIn: parent
                        width: Math.min(parent.width, parent.height) - 1; height: width; radius: width / 2
                        color: cal.look.today
                        visible: parent.isToday
                    }
                    Text {
                        anchors.centerIn: parent
                        text: parent.modelData > 0 ? parent.modelData : ""
                        font: cal.big ? Tokens.bodyStyleEmphasizedFont : Tokens.caption2StyleEmphasizedFont
                        // weekends grey, today on its disc (ref 15)
                        color: parent.isToday ? cal.look.todayInk
                             : (parent.index % 7 === 0 || parent.index % 7 === 6) ? cal.look.inkSecondary : cal.look.ink
                    }
                }
            }
        }
    }
}
