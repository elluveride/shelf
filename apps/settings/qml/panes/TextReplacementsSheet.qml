import QtQuick
import ShelfKit
import ShelfSettings

// Keyboard > Text Input > Text Replacements…: what is typed and what stands there instead (ShelfKit's TextBehavior). A row that is
// chosen lies in the two fields; Add with a word that is in the list already changes that one.
PaneSheet {
    id: sheet
    property string selected: ""
    readonly property var list: TextBehavior.replacements
    readonly property bool known: list.some((r) => r.replace === what.text.trim())
    readonly property bool spaced: /\s/.test(what.text.trim())
    title: qsTr("Text Replacements")
    message: qsTr("Works in TextEdit and in Jarvis: type the short form, then a space, a full stop or Return.")
    acceptText: qsTr("Done")
    cancelText: ""
    onOpenChanged: { selected = ""; what.text = ""; instead.text = ""; if (open) what.focusInput() }
    returnInRows: true
    readonly property bool canAdd: what.text.trim() !== "" && instead.text !== "" && !spaced && what.text.trim() !== instead.text
    onAccepted: { if (canAdd) add(); open = false }
    function add() {
        if (!canAdd || !TextBehavior.setReplacement(what.text, instead.text)) return
        selected = ""; what.text = ""; instead.text = ""
        what.focusInput()
    }

    Group {
        Item {
            width: parent.width
            height: 5 * (Tokens.settingsWifiFieldHeight + 4) + 8
            Text {
                visible: sheet.list.length === 0
                anchors.centerIn: parent
                text: qsTr("No Text Replacements"); font: Tokens.bodyFont; color: Tokens.labelTertiary
            }
            ListView {
                anchors.fill: parent; anchors.margins: 4
                clip: true
                model: sheet.list
                delegate: Rectangle {
                    id: line
                    required property var modelData
                    readonly property bool chosen: sheet.selected === modelData.replace
                    readonly property color ink: chosen ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
                    objectName: "replacementLine"
                    width: ListView.view.width; height: Tokens.settingsWifiFieldHeight + 4
                    radius: Tokens.filePanelFieldRadius
                    color: chosen ? Tokens.accent : "transparent"
                    Accessible.role: Accessible.ListItem
                    Accessible.name: qsTr("%1, replaced with %2").arg(modelData.replace).arg(modelData.with)
                    Text {
                        id: short_
                        x: Tokens.settingsGroupPadding; width: parent.width * 0.3
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.modelData.replace; textFormat: Text.PlainText; elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft; font: Tokens.bodyFont; color: line.ink
                    }
                    Text {
                        x: short_.x + short_.width + Tokens.settingsGroupPadding
                        width: parent.width - x - Tokens.settingsGroupPadding
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.modelData.with; textFormat: Text.PlainText; elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft; font: Tokens.bodyFont; color: line.ink
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { sheet.selected = line.modelData.replace; what.text = line.modelData.replace; instead.text = line.modelData.with }
                    }
                }
            }
        }
    }
    SheetField { id: what; inputName: "replaceWhat"; label: qsTr("Replace:"); onAccepted: if (what.text === "") sheet.open = false; else instead.focusInput() }
    SheetField { id: instead; inputName: "replaceWith"; label: qsTr("With:"); onAccepted: sheet.add() }
    Text {
        width: parent.width
        visible: sheet.spaced
        text: qsTr("The short form can\u2019t have a space in it.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }
    Row {
        spacing: Tokens.settingsTrailSpacing
        PushButton {
            objectName: "replacementAdd"
            text: sheet.known ? qsTr("Change") : qsTr("Add")
            enabled: sheet.canAdd
            onClicked: sheet.add()
        }
        PushButton {
            objectName: "replacementRemove"; text: qsTr("Remove")
            enabled: sheet.selected !== ""
            onClicked: { TextBehavior.removeReplacement(sheet.selected); sheet.selected = ""; what.text = ""; instead.text = ""; what.focusInput() }
        }
    }
}
