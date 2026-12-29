import QtQuick
import ShelfKit
import ShelfShell

// Calendar widget content. With events in the next days (CalendarEvents: Jarvis' local calendar) it is macOS' "Up Next".
// small: weekday, date and what is next, without events the month (ref 15); medium: the same beside the month; large: the
// month with bigger rows, the events under it. A click on an event opens it in Jarvis.
Item {
    id: cal
    property string size: "small"
    property QtObject look   // WidgetCard's colours
    property bool active: true   // clicks count: not in the gallery, not while widgets are edited
    readonly property var coming: CalendarEvents.coming
    readonly property bool busy: coming.length > 0
    Binding { target: CalendarEvents; property: "clock24h"; value: ShellSettings.clock24h }
    readonly property date today: MinuteClock.now
    readonly property var cells: {
        const y = today.getFullYear(), m = today.getMonth()
        const first = new Date(y, m, 1).getDay(), days = new Date(y, m + 1, 0).getDate()
        const out = []
        for (let i = 0; i < first; ++i) out.push(0)
        for (let d = 1; d <= days; ++d) out.push(d)
        return out
    }
    readonly property bool big: size === "large"

    // The next events that fit into `height`, under their days' names. `headed`: today gets one too.
    component UpNext: Column {
        id: next
        property bool headed: false
        spacing: Tokens.widgetsEventGap
        readonly property var rows: {
            const out = []
            let left = height, day = headed ? "" : qsTr("Today")
            for (const e of cal.coming) {
                const head = e.day !== day
                left -= Tokens.widgetsEventRow + (out.length ? spacing : 0) + (head ? Tokens.widgetsEventHeading + spacing : 0)
                if (left < 0) break
                if (head) out.push({ heading: day = e.day })
                out.push(e)
            }
            return out
        }
        Repeater {
            model: next.rows
            Item {
                id: row
                required property var modelData
                required property int index
                readonly property bool heading: modelData.heading !== undefined
                width: next.width
                height: heading ? Tokens.widgetsEventHeading : Tokens.widgetsEventRow
                Accessible.role: heading ? Accessible.Heading : Accessible.Button
                Accessible.name: heading ? modelData.heading : modelData.title
                Accessible.description: heading ? "" : modelData.day + ", " + modelData.time + (modelData.place ? ", " + modelData.place : "")
                Accessible.onPressAction: open()
                function open() {
                    if (heading || !cal.active) return
                    ShellState.notificationCenterOpen = false
                    CalendarEvents.open(modelData.key)
                }
                Text {
                    visible: row.heading
                    anchors.bottom: parent.bottom
                    text: (row.modelData.heading || "").toUpperCase()
                    font: Tokens.caption2StyleEmphasizedFont
                    color: cal.look.inkSecondary
                }
                Rectangle {
                    id: bar
                    visible: !row.heading
                    width: Tokens.widgetsEventBar; height: parent.height; radius: width / 2
                    color: cal.look.accent
                }
                Column {
                    visible: !row.heading
                    anchors { left: bar.right; leftMargin: Tokens.widgetsEventBarGap; right: parent.right; verticalCenter: parent.verticalCenter }
                    Text {
                        width: parent.width; elide: Text.ElideRight; maximumLineCount: 1
                        text: row.modelData.title || ""; textFormat: Text.PlainText
                        font: Tokens.subheadlineStyleEmphasizedFont
                        color: cal.look.ink
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight; maximumLineCount: 1
                        text: (row.modelData.time || "") + (row.modelData.place && cal.big ? " \u00b7 " + row.modelData.place : ""); textFormat: Text.PlainText
                        font: Tokens.caption1StyleFont
                        color: cal.look.inkSecondary
                    }
                }
                TapHandler { enabled: !row.heading && cal.active; onTapped: row.open() }
            }
        }
    }

    Column {   // small with events, medium: weekday + big date on the left
        id: date
        visible: cal.size === "medium" || (cal.size === "small" && cal.busy)
        width: cal.size === "small" ? parent.width : parent.width * 0.42
        spacing: 0
        Text {
            text: Qt.formatDate(cal.today, "dddd").toUpperCase()
            font: Tokens.caption2StyleEmphasizedFont
            color: cal.look.accent
        }
        Text {
            text: cal.today.getDate()
            font: Tokens.widgetTempFont
            color: cal.look.ink
        }
        Text {
            visible: !cal.busy
            text: qsTr("No upcoming events")
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            font: Tokens.subheadlineStyleFont
            color: cal.look.inkSecondary
        }
    }
    UpNext {
        visible: cal.big ? cal.busy : date.visible
        headed: cal.big
        anchors { left: parent.left; bottom: parent.bottom }
        width: date.visible ? date.width : parent.width
        height: parent.height - (cal.big ? month.height + month.spacing : date.height)
    }

    Column {
        id: month
        visible: cal.size !== "small" || !cal.busy
        anchors.right: parent.right
        width: cal.size === "medium" ? parent.width * 0.55 : parent.width
        height: cal.big && cal.busy ? parent.height * Tokens.widgetsEventsMonth : parent.height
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
