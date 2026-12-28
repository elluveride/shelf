import QtQuick
import ShelfKit
import ShelfSettings

// General > Login Items & Extensions: the apps opened at login (~/.config/autostart), with a switch each, − and +.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    property string selected: ""
    Component.onCompleted: LoginItems.refresh()
    component Note: Text {
        x: Tokens.settingsGroupPadding
        width: parent ? parent.width - 2 * x : 0
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }

    SectionHeader { first: true; text: qsTr("Open at Login"); detail: qsTr("These items open by themselves when you log in.") }
    Group {
        SettingRow { visible: LoginItems.items.length === 0; label: qsTr("No Items"); enabled: false }
        Repeater {
            model: LoginItems.items
            SettingRow {
                id: item
                required property var modelData
                objectName: "loginItem"
                label: modelData.name
                labelColor: pane.selected === modelData.id ? Tokens.accent : Tokens.labelPrimary
                clickable: true
                onClicked: pane.selected = pane.selected === modelData.id ? "" : modelData.id
                Switch { checked: item.modelData.enabled; onToggled: (v) => LoginItems.setEnabled(item.modelData.id, v) }
            }
        }
    }
    Row {
        anchors.right: parent.right
        spacing: Tokens.settingsTrailSpacing
        PushButton {
            objectName: "loginRemove"
            text: qsTr("Remove"); enabled: pane.selected !== "" && LoginItems.items.some((i) => i.id === pane.selected)
            onClicked: { LoginItems.remove(pane.selected); pane.selected = "" }
        }
        PopupButton {
            objectName: "loginAdd"
            value: qsTr("Add…")
            options: LoginItems.apps.map((a) => ({ value: a.id, text: a.name }))
            onActivated: (id) => LoginItems.add(id)
        }
    }
    Note { text: qsTr("Removed items go to the Trash. The Dock can add an app too: Options > Open at Login.") }

    SectionHeader { visible: LoginItems.background.length > 0; text: qsTr("App Background Activity"); detail: qsTr("These items can run in the background, even when no window is open. Turning one off also stops it.") }
    Group {
        visible: LoginItems.background.length > 0
        Repeater {
            model: LoginItems.background
            SettingRow {
                id: bg
                required property var modelData
                objectName: "backgroundItem"
                label: modelData.name
                detail: modelData.app ? "" : modelData.id
                Switch { checked: bg.modelData.enabled; onToggled: (v) => LoginItems.setBackground(bg.modelData.id, bg.modelData.app, v) }
            }
        }
    }
}
