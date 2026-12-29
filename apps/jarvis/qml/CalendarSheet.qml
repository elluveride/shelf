import QtQuick
import ShelfKit
import ShelfJarvis

// Jarvis' local calendar over the conversation: one event (clicked in the Calendar widget). Everything it shows
// is text from outside: always plain text, never markup.
Sheet {
    id: sheet
    objectName: "calendarSheet"
    readonly property var info: Agent.calendar
    property var kept: ({})       // what it says while it fades out
    onInfoChanged: { if (info.kind) kept = info; asking = false }
    property bool asking: false   // Delete was pressed: sure?
    readonly property bool gone: kept.kind === "gone"

    open: info.kind !== undefined
    anchors.fill: parent
    z: 100
    color: Qt.rgba(Tokens.finderSheet.r, Tokens.finderSheet.g, Tokens.finderSheet.b, 1)
    scrim: Tokens.sheetScrim
    panelWidth: Tokens.jarvisAppCalendarWidth
    panelHeight: col.height + 2 * Tokens.jarvisAppCalendarPadding
    onOpenChanged: if (open) keys.forceActiveFocus()
    function capital(s) { return s.charAt(0).toUpperCase() + s.slice(1) }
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
        Keys.onReturnPressed: sheet.back()   // Delete takes a click
        Keys.onEnterPressed: sheet.back()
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
                        text: sheet.asking ? qsTr("Delete “%1”?").arg(sheet.kept.title) : sheet.gone ? qsTr("This event is no longer in your calendar.") : sheet.kept.title || ""
                        font: Tokens.title3StyleEmphasizedFont
                        color: Tokens.labelPrimary
                        maximumLineCount: 4; elide: Text.ElideRight
                    }
                    Line { objectName: "calendarWhen"; text: sheet.asking ? qsTr("This can't be undone.") : sheet.capital(sheet.kept.when || "") }
                    Line { objectName: "calendarPlace"; text: sheet.asking ? "" : sheet.kept.place || "" }
                }
            }
            Item {
                visible: !sheet.gone && !sheet.asking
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
                    visible: !sheet.gone && !sheet.asking
                    text: qsTr("Delete…")
                    onClicked: sheet.asking = true
                }
                Row {
                    anchors.right: parent.right
                    spacing: Tokens.jarvisAppChipGap
                    Button { objectName: "calendarCancel"; visible: sheet.asking; text: qsTr("Cancel"); onClicked: sheet.asking = false }
                    Button {
                        id: done
                        objectName: sheet.asking ? "calendarDeleteNow" : "calendarDone"
                        primary: !sheet.asking
                        destructive: sheet.asking
                        text: sheet.asking ? qsTr("Delete") : qsTr("Done")
                        onClicked: if (sheet.asking) Agent.deleteEvent(); else Agent.closeCalendar()
                    }
                }
            }
        }
    }
}
