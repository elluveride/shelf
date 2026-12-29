import QtQuick
import ShelfKit
import ShelfJarvis

// Jarvis' local calendar over the conversation: one event (clicked in the Calendar widget), or what a calendar file
// (.ics) holds, with the question whether to add it. Everything it shows is text from outside: always plain text, never markup.
Sheet {
    id: sheet
    objectName: "calendarSheet"
    readonly property var info: Agent.calendar
    property var kept: ({})       // what it says while it fades out
    onInfoChanged: { if (info.kind) kept = info; asking = false; armed = false; arming.restart() }
    property bool asking: false   // Delete was pressed: sure?
    readonly property string kind: kept.kind || ""
    readonly property bool event: kind === "event"
    // a file: what Add would do
    readonly property int fresh: kept.new || 0
    readonly property int changed: kept.changed || 0
    readonly property bool addable: kind === "file" && fresh + changed > 0
    // Return, typed for what stood here before the file was opened, must not add it
    property bool armed: false
    Timer { id: arming; interval: Tokens.jarvisSheetArmMs; onTriggered: sheet.armed = true }
    // an import that was undone
    readonly property int stayed: (kept.kept || []).length + (kept.more || 0)      // changed since: they stay
    readonly property string leftText: {
        const names = (kept.kept || []).map((t) => qsTr("“%1”").arg(t))
        if (kept.more) names.push(qsTr("%1 more").arg(kept.more))
        const all = names.length > 1 ? qsTr("%1 and %2").arg(names.slice(0, -1).join(", ")).arg(names[names.length - 1]) : names.join("")
        return stayed === 0 ? "" : stayed === 1 ? qsTr("%1 was changed since, so it stays as it is.").arg(all) : qsTr("%1 were changed since, so they stay as they are.").arg(all)
    }
    function events(n) { return n === 1 ? qsTr("1 event") : qsTr("%1 events").arg(n) }
    readonly property string headline: {
        switch (kind) {
        case "event": return asking ? qsTr("Delete “%1”?").arg(kept.title) : kept.title
        case "gone": return qsTr("This event is no longer in your calendar.")
        case "file": return !addable ? (kept.same === 1 ? qsTr("This event is already in your calendar.") : qsTr("These events are already in your calendar."))
                            : !changed ? qsTr("Add %1 to your calendar?").arg(events(fresh))
                            : !fresh ? qsTr("Update %1 in your calendar?").arg(events(changed))
                            : qsTr("Add %1 to your calendar and update %2?").arg(events(fresh)).arg(events(changed))
        case "added": return fresh && changed ? qsTr("%1 added, %2 updated.").arg(events(fresh)).arg(events(changed))
                             : fresh ? qsTr("%1 added to your calendar.").arg(events(fresh)) : qsTr("%1 updated in your calendar.").arg(events(changed))
        case "undone": return !kept.removed && !kept.restored ? (stayed ? qsTr("Nothing was undone.") : qsTr("There was nothing left to undo."))
                              : kept.removed && kept.restored ? qsTr("%1 removed again, %2 as before.").arg(events(kept.removed)).arg(events(kept.restored))
                              : kept.removed ? qsTr("%1 removed from your calendar again.").arg(events(kept.removed)) : qsTr("%1 in your calendar as before.").arg(events(kept.restored))
        case "error": return kept.undoing ? qsTr("The import can't be undone.") : qsTr("The calendar file can't be added.")
        }
        return ""
    }
    readonly property string detail: asking ? (kept.repeats ? qsTr("It repeats %1. This can't be undone.").arg(kept.repeats) : qsTr("This can't be undone."))
                                     : event ? capital(kept.when) + (kept.repeats ? "\n" + capital(kept.repeats) : "") : kind === "file" ? kept.file || "" : kind === "undone" ? leftText : kept.message || ""
    function capital(s) { return s.charAt(0).toUpperCase() + s.slice(1) }

    open: info.kind !== undefined
    anchors.fill: parent
    z: 100
    color: Qt.rgba(Tokens.finderSheet.r, Tokens.finderSheet.g, Tokens.finderSheet.b, 1)
    scrim: Tokens.sheetScrim
    panelWidth: Tokens.jarvisAppCalendarWidth
    panelHeight: col.height + 2 * Tokens.jarvisAppCalendarPadding
    onOpenChanged: if (open) keys.forceActiveFocus()
    function back() { if (asking) asking = false; else Agent.closeCalendar() }

    component Line: Text {
        width: parent ? parent.width : 0
        visible: text !== ""
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        font: Tokens.bodyStyleFont
        color: Tokens.labelSecondary
    }
    component Button: PushButton {
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: clicked()
    }

    Item {
        id: keys
        anchors.fill: parent
        Keys.onEscapePressed: sheet.back()
        Keys.onPressed: (e) => { if (e.matches(StandardKey.Undo)) { Agent.undoCalendar(); e.accepted = true } }
        Keys.onReturnPressed: enter()
        Keys.onEnterPressed: enter()
        function enter() { if (!sheet.addable) sheet.back(); else if (sheet.armed) Agent.addCalendar() }   // Delete takes a click
        Column {
            id: col
            x: Tokens.jarvisAppCalendarPadding; y: x
            width: parent.width - 2 * x
            spacing: Tokens.jarvisAppRichCardGap
            Row {
                width: parent.width
                spacing: Tokens.jarvisAppRichCardGap
                SFSymbol { id: glyph; name: "calendar"; color: Tokens.accent; pointSize: Tokens.jarvisAppRichCardIcon }
                Column {
                    width: parent.width - glyph.width - parent.spacing
                    spacing: Tokens.jarvisAppNoticeGap / 2
                    Line {
                        objectName: "calendarTitle"
                        text: sheet.headline
                        font: Tokens.title3StyleEmphasizedFont
                        color: Tokens.labelPrimary
                        maximumLineCount: 4; elide: Text.ElideRight
                    }
                    Line { objectName: "calendarWhen"; text: sheet.detail }
                    Line { objectName: "calendarPlace"; text: sheet.event && !sheet.asking ? sheet.kept.place || "" : "" }
                }
            }
            Flickable {      // what the event's file says about it
                id: about
                Scroller { of: about }
                visible: sheet.event && !sheet.asking && notes.text !== ""
                width: parent.width
                height: Math.min(contentHeight, Tokens.jarvisCodeMaxHeight)
                contentHeight: notes.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Line { id: notes; objectName: "calendarNotes"; width: about.width; text: sheet.kept.notes || ""; font: Tokens.subheadlineStyleFont }
            }
            Rectangle {      // a file's events
                visible: sheet.kind === "file"
                width: parent.width
                height: Math.min(list.contentHeight, Tokens.jarvisAppCalendarList)
                radius: Tokens.jarvisAppRowRadius
                color: Tokens.jarvisAppComposer
                border.width: 1; border.color: Tokens.jarvisAppComposerStroke
                ListView {
                    id: list
                    Scroller { of: list }
                    objectName: "calendarList"
                    anchors.fill: parent
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: sheet.kept.events || []
                    footer: Line {
                        x: Tokens.jarvisAppRowPadX; width: list.width - 2 * x; height: visible ? Tokens.jarvisAppChipHeight : 0
                        text: sheet.kept.more ? qsTr("and %1 more").arg(sheet.kept.more) : ""
                        font: Tokens.subheadlineStyleFont
                    }
                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        objectName: "calendarRow-" + index
                        width: list.width
                        height: texts.height + 2 * Tokens.jarvisAppNoticeGap
                        Accessible.role: Accessible.ListItem
                        Accessible.name: modelData.title
                        Accessible.description: [when.text, mark.text].filter((t) => t).join(", ")
                        Column {
                            id: texts
                            x: Tokens.jarvisAppRowPadX; y: Tokens.jarvisAppNoticeGap
                            width: parent.width - 2 * x
                            Line { text: row.modelData.title; width: parent.width - (mark.visible ? mark.width + 2 * Tokens.jarvisAppRowPadX : 0); wrapMode: Text.NoWrap; elide: Text.ElideRight; font: Tokens.emphasizedFont; color: Tokens.labelPrimary }
                            Line {
                                id: when
                                font: Tokens.subheadlineStyleFont
                                text: [sheet.capital(row.modelData.when), row.modelData.repeats, row.modelData.place, row.modelData.alert ? qsTr("alert: %1").arg(row.modelData.alert) : ""].filter((t) => t).join(" \u00b7 ")
                            }
                        }
                        Text {
                            id: mark
                            anchors { right: parent.right; rightMargin: 2 * Tokens.jarvisAppRowPadX }   // clear of the scroll bar
                            y: Tokens.jarvisAppNoticeGap
                            visible: text !== ""
                            text: row.modelData.state === "same" ? qsTr("Already there") : row.modelData.state === "changed" ? qsTr("Changed") : ""
                            font: Tokens.subheadlineStyleFont
                            color: Tokens.labelSecondary
                        }
                        Rectangle { visible: row.index > 0; x: Tokens.jarvisAppRowPadX; width: parent.width - x; height: 1; color: Tokens.separator }
                    }
                }
            }
            Line { objectName: "calendarNotice"; text: sheet.kind === "file" ? (sheet.kept.notes || []).join("\n") : ""; font: Tokens.subheadlineStyleFont }
            Item {
                visible: sheet.event && !sheet.asking
                width: parent.width
                height: alert.height
                Line { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Alert"); color: Tokens.labelPrimary }
                PopupButton {
                    id: alert
                    objectName: "calendarAlert"
                    anchors.right: parent.right
                    options: sheet.kept.alerts || []
                    value: sheet.kept.alert
                    Accessible.role: Accessible.ComboBox
                    Accessible.name: qsTr("Alert")
                    Accessible.description: text
                    Accessible.onPressAction: openByKey()
                    onActivated: (minutes) => Agent.setEventAlert(minutes)
                }
            }
            Item {
                width: parent.width
                height: done.height
                Button {
                    objectName: "calendarDelete"
                    visible: sheet.event && !sheet.asking
                    text: qsTr("Delete…")
                    onClicked: sheet.asking = true
                }
                Button {
                    objectName: "calendarUndo"
                    visible: sheet.kind === "added"
                    text: qsTr("Undo")
                    onClicked: Agent.undoCalendar()
                }
                Row {
                    anchors.right: parent.right
                    spacing: Tokens.jarvisAppChipGap
                    Button { objectName: "calendarCancel"; visible: sheet.asking || sheet.addable; text: qsTr("Cancel"); onClicked: sheet.back() }
                    Button {      // of a repeating event
                        objectName: "calendarDeleteOne"
                        visible: sheet.asking && !!sheet.kept.repeats
                        destructive: true
                        text: qsTr("Delete This Date")
                        onClicked: Agent.deleteEvent(false)
                    }
                    Button {
                        id: done
                        objectName: sheet.asking ? "calendarDeleteNow" : sheet.addable ? "calendarAdd" : "calendarDone"
                        primary: !sheet.asking
                        destructive: sheet.asking
                        text: sheet.asking ? (sheet.kept.repeats ? qsTr("Delete All") : qsTr("Delete")) : sheet.addable ? (sheet.fresh ? qsTr("Add") : qsTr("Update")) : qsTr("Done")
                        onClicked: if (sheet.asking) Agent.deleteEvent(true); else if (sheet.addable) Agent.addCalendar(); else Agent.closeCalendar()
                    }
                }
            }
        }
    }
}
