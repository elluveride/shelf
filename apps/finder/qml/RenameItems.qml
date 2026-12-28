import QtQuick
import ShelfKit
import ShelfFinder

// File > Rename Items: Replace Text, Add Text or Format, with an example, like Finder's sheet. Nothing happens before Rename,
// and then all of the items get their names or none does (FileOps.batchRename).
Sheet {
    id: rs
    required property var window
    property var browser: null
    property var urls: []
    property var names: []
    property var folders: []
    property string mode: "replace"
    property bool before: false
    property string style: "index"
    property string problem: ""
    panelY: Tokens.finderToolbarHeight + 20
    panelWidth: Tokens.finderSheetWidth
    panelHeight: col.height + 2 * Tokens.finderSheetPadding

    function present(b) {
        browser = b
        urls = b.selectedInOrder()
        const entries = urls.map(u => b.entryFor(u))
        names = entries.map(e => decodeURIComponent(e.url.replace(/\/+$/, "").split("/").pop()))
        folders = entries.map(e => e.isDir)
        find.text = ""; replacement.text = ""; added.text = ""; start.text = "1"
        base.text = names.length && !folders[0] ? names[0].replace(/\.[^.]*$/, "") : names[0] || ""
        problem = ""
        open = true
        focusFirst()
    }
    function focusFirst() { (mode === "replace" ? find : mode === "add" ? added : base).focusIt() }
    function close() { open = false; if (browser) browser.focusView() }
    readonly property var options: mode === "replace" ? { mode: mode, find: find.text, "with": replacement.text }
                                 : mode === "add" ? { mode: mode, text: added.text, before: before }
                                 : { mode: mode, style: style, base: base.text, start: parseInt(start.text) || 0, before: before }
    readonly property var example: open && names.length ? FileOps.batchNames([names[0]], [folders[0]], options)[0] : ""
    readonly property bool ready: mode === "replace" ? find.text !== "" : mode === "add" ? added.text !== "" : true
    onOptionsChanged: problem = ""
    function accept() {
        if (!open || !ready) return
        const made = FileOps.batchNames(names, folders, options)
        problem = FileOps.batchRename(urls, made)
        if (problem === "") close()
    }

    component Field: Rectangle {
        property alias text: input.text
        property alias validator: input.validator
        property string label
        function focusIt() { input.forceActiveFocus(); input.selectAll() }
        width: 160; height: Tokens.finderSheetRowHeight - 4
        radius: 5
        color: Tokens.finderField
        border.width: 1; border.color: input.activeFocus ? Tokens.accent : Tokens.separator
        TextInput {
            id: input
            anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
            verticalAlignment: TextInput.AlignVCenter
            font: Tokens.bodyFont; color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight; selectedTextColor: color
            clip: true
            activeFocusOnTab: true
            Accessible.name: parent.label
            Keys.onReturnPressed: rs.accept()
            Keys.onEnterPressed: rs.accept()
            Keys.onEscapePressed: rs.close()
        }
    }
    component Label: Text { height: Tokens.finderSheetRowHeight - 4; verticalAlignment: Text.AlignVCenter; font: Tokens.bodyFont; color: Tokens.labelPrimary }
    component Segments: Rectangle {
        id: seg
        property var choices: []     // [[value, title]]
        property var current
        signal picked(var value)
        width: row.width + 4; height: Tokens.finderSheetRowHeight - 4
        radius: height / 2
        color: Tokens.settingsControl
        Row {
            id: row
            x: 2; y: 2
            Repeater {
                model: seg.choices
                Rectangle {
                    required property var modelData
                    readonly property bool on: seg.current === modelData[0]
                    width: t.implicitWidth + 20; height: seg.height - 4; radius: height / 2
                    color: on ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : "transparent"
                    Text { id: t; anchors.centerIn: parent; text: parent.modelData[1]; font: Tokens.subheadlineStyleFont; color: parent.on ? "white" : Tokens.labelPrimary }
                    TapHandler { onTapped: seg.picked(parent.modelData[0]) }
                }
            }
        }
    }

    Column {
        id: col
        x: Tokens.finderSheetPadding; y: Tokens.finderSheetPadding
        width: parent.width - 2 * x
        spacing: 12
        Text { text: "Rename " + rs.urls.length + " Items:"; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
        Segments {
            choices: [["replace", "Replace Text"], ["add", "Add Text"], ["format", "Format"]]
            current: rs.mode
            onPicked: (v) => { rs.mode = v; rs.focusFirst() }
        }
        Row {
            visible: rs.mode === "replace"
            spacing: 8
            Label { text: "Find:" }
            Field { id: find; label: "Find" }
            Label { text: "Replace with:" }
            Field { id: replacement; label: "Replace with" }
        }
        Row {
            visible: rs.mode === "add"
            spacing: 8
            Field { id: added; label: "Text to add"; width: 230 }
            Segments { choices: [[false, "after name"], [true, "before name"]]; current: rs.before; onPicked: (v) => rs.before = v }
        }
        Row {
            visible: rs.mode === "format"
            spacing: 8
            Segments { choices: [["index", "Name and Index"], ["counter", "Name and Counter"], ["date", "Name and Date"]]; current: rs.style; onPicked: (v) => rs.style = v }
        }
        Row {
            visible: rs.mode === "format"
            spacing: 8
            Label { text: "Custom Format:" }
            Field { id: base; label: "Custom format" }
            Label { visible: rs.style !== "date"; text: "Start numbers at:" }
            Field { id: start; label: "Start numbers at"; visible: rs.style !== "date"; width: 60; validator: IntValidator { bottom: 0; top: 99999999 } }
        }
        Row {
            visible: rs.mode === "format"
            spacing: 8
            Label { text: "Where:" }
            Segments { choices: [[false, "after name"], [true, "before name"]]; current: rs.before; onPicked: (v) => rs.before = v }
        }
        Text {
            width: parent.width
            text: rs.problem !== "" ? rs.problem : "Example: " + rs.example
            font: Tokens.subheadlineStyleFont
            color: rs.problem !== "" ? Tokens.finderTagRed : Tokens.labelSecondary
            wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideMiddle
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            Rectangle {
                width: Tokens.finderSheetButtonWidth; height: Tokens.finderAlertButtonHeight; radius: height / 2
                color: Tokens.settingsControl
                Text { anchors.centerIn: parent; text: "Cancel"; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                TapHandler { onTapped: rs.close() }
            }
            Rectangle {
                width: Tokens.finderSheetButtonWidth; height: Tokens.finderAlertButtonHeight; radius: height / 2
                color: Window.active ? Tokens.accent : Tokens.settingsControl; opacity: rs.ready ? 1 : 0.5
                Text { anchors.centerIn: parent; text: "Rename"; font: Tokens.bodyFont; color: Window.active ? "white" : Tokens.labelPrimary }
                TapHandler { enabled: rs.ready; onTapped: rs.accept() }
            }
        }
    }
}
