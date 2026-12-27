import QtQuick
import ShelfKit
import ShelfSettings

// Keyboard > Input Sources > Edit…: the layouts KWin switches between, in the input menu's order. + turns the sheet into the list of
// everything xkb has, with a search field.
PaneSheet {
    id: sheet
    property int selected: -1
    property bool adding: false
    property string choice: ""
    title: adding ? qsTr("Add an Input Source") : qsTr("Input Sources")
    message: adding ? "" : qsTr("Control-Space changes back to the last source, Control-Option-Space to the next. The login window keeps the layout this computer was set up with, and the lock screen one that can type a password.")
    acceptText: adding ? qsTr("Add") : qsTr("Done")
    cancelText: adding ? qsTr("Cancel") : ""
    acceptEnabled: !adding || choice !== ""
    onOpenChanged: { adding = false; selected = -1 }
    onAddingChanged: { choice = ""; find.text = ""; if (adding) find.focusInput() }
    onAccepted: {
        if (!adding) { open = false; return }
        KeyboardSettings.addSource(choice)
        adding = false
        selected = KeyboardSettings.inputSources.length - 1
    }
    onCanceled: if (adding) { adding = false; open = true }

    component Line: Rectangle {
        id: line
        property string badge
        property string text
        property bool chosen
        signal picked()
        width: parent ? parent.width : 0
        height: Tokens.settingsWifiFieldHeight + 4
        radius: Tokens.filePanelFieldRadius
        color: chosen ? Tokens.accent : "transparent"
        Accessible.role: Accessible.ListItem
        Accessible.name: text
        Text {
            id: letters
            x: Tokens.settingsGroupPadding; width: 24
            visible: line.badge !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: line.badge; font: Tokens.subheadlineStyleFont
            color: line.chosen ? Tokens.settingsLabelOnAccent : Tokens.labelSecondary
        }
        Text {
            x: line.badge !== "" ? letters.x + letters.width + 4 : Tokens.settingsGroupPadding
            width: parent.width - x - Tokens.settingsGroupPadding
            anchors.verticalCenter: parent.verticalCenter
            text: line.text; elide: Text.ElideRight; font: Tokens.bodyFont
            color: line.chosen ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
        }
        MouseArea { anchors.fill: parent; onClicked: line.picked() }
    }

    SheetField { id: find; inputName: "sourceSearch"; visible: sheet.adding; label: qsTr("Search:"); labelWidth: 60 }
    Group {
        Item {
            width: parent.width
            height: sheet.adding ? 200 : 4 * (Tokens.settingsWifiFieldHeight + 4) + 8
            ListView {
                objectName: "inputSourceList"
                anchors.fill: parent; anchors.margins: 4
                clip: true
                model: sheet.adding ? KeyboardSettings.otherSources(find.text) : KeyboardSettings.inputSources
                delegate: Line {
                    required property var modelData
                    required property int index
                    objectName: "inputSourceLine"
                    width: ListView.view.width
                    badge: sheet.adding ? "" : modelData.badge
                    text: modelData.name
                    chosen: sheet.adding ? sheet.choice === modelData.id : sheet.selected === index
                    onPicked: if (sheet.adding) sheet.choice = modelData.id; else sheet.selected = index
                }
            }
        }
    }
    Row {
        visible: !sheet.adding
        spacing: Tokens.settingsTrailSpacing
        PushButton { objectName: "sourceAdd"; text: qsTr("Add…"); enabled: KeyboardSettings.canAddSource; onClicked: sheet.adding = true }
        PushButton {
            objectName: "sourceRemove"; text: qsTr("Remove")
            enabled: KeyboardSettings.inputSources.length > 0 && KeyboardSettings.canRemoveSource(sheet.selected)
            onClicked: { KeyboardSettings.removeSource(sheet.selected); sheet.selected = -1 }
        }
        PushButton {
            objectName: "sourceUp"; text: qsTr("Move Up"); enabled: sheet.selected > 0
            onClicked: if (KeyboardSettings.moveSource(sheet.selected, sheet.selected - 1)) --sheet.selected
        }
        PushButton {
            text: qsTr("Move Down"); enabled: sheet.selected >= 0 && sheet.selected < KeyboardSettings.inputSources.length - 1
            onClicked: if (KeyboardSettings.moveSource(sheet.selected, sheet.selected + 1)) ++sheet.selected
        }
    }
    Row {
        visible: !sheet.adding
        spacing: 8
        CheckBox {
            anchors.verticalCenter: parent.verticalCenter
            checked: !ShellSettings.menuBarHidden.includes("input")
            Accessible.name: qsTr("Show Input menu in menu bar")
            onToggled: (v) => ShellSettings.setMenuBarShown("input", v)
        }
        Text { text: qsTr("Show Input menu in menu bar"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
    }
}
