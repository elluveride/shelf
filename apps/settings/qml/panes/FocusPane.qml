import QtQuick
import ShelfKit
import ShelfSettings

// Focus (Golden Gate): the Focus list (Shelf has one Focus, Do Not Disturb, wired to its notification server) and
// the Focus options macOS shares across devices, which have no meaning on Shelf.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    Group {
        LinkRow {
            label: qsTr("Do Not Disturb"); icon: "moon.fill"; iconColor: "indigo"; target: "focus/dnd"
            onOpen: (t) => pane.navigate(t)
            Text {
                text: ShellSettings.doNotDisturbActive ? qsTr("On") : ShellSettings.focusScheduleEnabled ? qsTr("Scheduled") : ""
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
    }
    Item {
        width: parent.width
        height: addFocus.height
        Tip {
            id: addFocus
            anchors.right: parent.right
            reason: qsTr("Shelf has a single Focus, Do Not Disturb.")
            PushButton { text: qsTr("Add Focus…") }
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
