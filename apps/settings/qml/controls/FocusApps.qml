import QtQuick
import ShelfKit
import ShelfSettings

// "Allowed Notifications" of a Focus mode ("dnd" too): the apps whose banners and sounds still come through, and the
// sheet that adds more of them (every installed app, and whatever else has sent a notification).
Column {
    id: fa
    property string focusId
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    property int revision: 0   // focusMode() is a call: read it again after every change
    Connections { target: ShellSettings; function onChanged() { fa.revision += 1 } }
    readonly property var current: { fa.revision; return ShellSettings.focusMode(fa.focusId).apps || [] }

    SectionHeader { text: qsTr("Allowed Notifications") }
    Group {
        SettingRow {
            visible: fa.current.length === 0
            label: qsTr("No apps allowed")
            detail: qsTr("Every notification waits silently in Notification Center. Critical alerts always show.")
        }
        Repeater {
            model: fa.current
            SettingRow {
                id: appRow
                required property var modelData
                required property int index
                topSeparator: index > 0
                label: modelData.name || modelData.key
                PushButton { objectName: "focusAppRemove" + appRow.index; text: qsTr("Remove"); onClicked: ShellSettings.setFocusApp(fa.focusId, appRow.modelData.key, "", false) }
            }
        }
    }
    FooterButtons {
        PushButton { objectName: "focusAddApps"; text: qsTr("Add Apps\u2026"); onClicked: { search.text = ""; picker.open = true; search.focusInput() } }
    }

    PaneSheet {
        id: picker
        objectName: "focusAppSheet"
        title: qsTr("Allow notifications from")
        cancelText: ""
        onAccepted: open = false
        readonly property var all: {
            if (!open) return []
            const out = AppsModel.all().map((a) => ({ key: a.appId, name: a.name, icon: a.icon }))
            for (const n of ShellSettings.notificationApps)   // senders without a desktop entry
                if (!out.some((a) => a.key === n.key || a.name === n.name)) out.push({ key: n.key, name: n.name, icon: n.icon })
            return out.sort((a, b) => a.name.localeCompare(b.name))
        }
        SheetField { id: search; labelWidth: Tokens.focusLabelWidth; label: qsTr("Search:"); inputName: "focusAppSearch" }
        Rectangle {
            width: parent ? parent.width : 0
            height: Tokens.focusAppListHeight
            radius: Tokens.settingsGroupRadius
            color: Tokens.settingsGroup
            clip: true
            ListView {
                id: list
                Scroller { of: list }
                objectName: "focusAppList"
                anchors.fill: parent
                boundsBehavior: Flickable.StopAtBounds
                model: picker.all.filter((a) => a.name.toLowerCase().includes(search.text.trim().toLowerCase()))
                delegate: SettingRow {
                    id: pick
                    required property var modelData
                    required property int index
                    readonly property bool on: fa.current.some((a) => a.key === modelData.key)
                    width: list.width
                    topSeparator: index > 0
                    checkable: true
                    checked: on
                    label: modelData.name
                    clickable: true
                    onClicked: toggle()
                    onCheckToggled: toggle()
                    function toggle() { ShellSettings.setFocusApp(fa.focusId, modelData.key, modelData.name, !on) }
                    AppIcon { name: pick.modelData.icon; size: Tokens.settingsLinkIcon }
                }
            }
        }
    }
}
