import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// Focus (Golden Gate): the modes (Do Not Disturb and the custom ones, each with its own pane), Add Focus…, and the
// Focus options macOS shares across devices, which have no meaning on Shelf.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    Group {
        ValueLinkRow {
            label: qsTr("Do Not Disturb"); icon: "moon.fill"; iconColor: "indigo"; target: "focus/dnd"
            value: ShellSettings.doNotDisturbActive ? qsTr("On") : ShellSettings.focusScheduleEnabled ? qsTr("Scheduled") : ""
            onOpen: (t) => pane.navigate(t)
        }
        Repeater {
            model: ShellSettings.focusModes
            ValueLinkRow {
                id: modeRow
                required property var modelData
                objectName: "focusMode-" + modelData.id
                topSeparator: true
                label: modelData.name; icon: modelData.icon; iconColor: modelData.color; target: Panes.focusPrefix + modelData.id
                value: ShellSettings.activeFocusId === modelData.id ? qsTr("On") : modelData.scheduleEnabled ? qsTr("Scheduled") : ""
                onOpen: (t) => { Panes.focusTitles[modeRow.modelData.id] = modeRow.modelData.name; pane.navigate(t) }
            }
        }
    }
    FooterButtons {
        PushButton { objectName: "addFocus"; text: qsTr("Add Focus…"); onClicked: { add.pick(add.presets[0]); add.open = true; look.focusName() } }
    }
    PaneSheet {
        id: add
        objectName: "addFocusSheet"
        property string name
        property string icon: "star"
        property string color: "blue"
        readonly property var presets: [
            { name: "", text: qsTr("Custom"), icon: "star", color: "blue" },
            { name: qsTr("Work"), icon: "briefcase.fill", color: "cyan" },
            { name: qsTr("Study"), icon: "graduationcap", color: "orange" },
            { name: qsTr("Sleep"), icon: "bed.double.fill", color: "indigo" },
            { name: qsTr("Gaming"), icon: "gamecontroller", color: "purple" },
            { name: qsTr("Fitness"), icon: "figure.walk.motion", color: "green" },
            { name: qsTr("Reading"), icon: "book.fill", color: "red" }]
        function pick(p) { name = p.name; icon = p.icon; color = p.color }
        title: qsTr("Add a Focus")
        message: qsTr("While it is on, only the apps you allow show notifications.")
        acceptText: qsTr("Add")
        acceptEnabled: name.trim() !== ""
        onAccepted: {
            const id = ShellSettings.addFocus(name, icon, color)
            open = false
            Panes.focusTitles[id] = name.trim()
            pane.navigate(Panes.focusPrefix + id)
        }
        Flow {
            width: parent ? parent.width : 0
            spacing: Tokens.settingsTrailSpacing
            Repeater {
                model: add.presets
                PushButton {
                    required property var modelData
                    objectName: "focusPreset-" + modelData.icon
                    text: modelData.text || modelData.name
                    primary: add.icon === modelData.icon && add.name === modelData.name
                    onClicked: add.pick(modelData)
                }
            }
        }
        FocusLook {
            id: look
            name: add.name; icon: add.icon; color: add.color
            onNameEdited: (n) => add.name = n
            onIconPicked: (i) => add.icon = i
            onColorPicked: (c) => add.color = c
            onAccepted: if (add.acceptEnabled) add.accepted()
        }
    }
    Group {
        TipRow {
            label: qsTr("Share across devices")
            detail: qsTr("Focus is shared across your devices, and turning one on for this device will turn it on for all of them.")
            reason: qsTr("Shelf doesn't sync with other devices.")
            Switch { checked: false }
        }
    }
    Group {
        TipRow {
            label: qsTr("Focus status")
            detail: qsTr("When you give an app permission, it can share that you have notifications silenced when using Focus.")
            reason: qsTr("No Linux app asks for Focus status; apps just see their notifications held back.")
            Text { text: qsTr("Off"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
        }
    }
}
