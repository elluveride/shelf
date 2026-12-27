import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes

// Focus > <a custom mode>: on/off, name, icon and colour, allowed apps, schedule, delete. Everything is a ShellSettings
// key under FocusModes/<id>/ that the running shell follows live.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    readonly property string focusId: paneId.slice(Panes.focusPrefix.length)
    property int revision: 0
    Connections { target: ShellSettings; function onChanged() { pane.revision += 1 } }
    readonly property var mode: { pane.revision; return ShellSettings.focusMode(focusId) }
    readonly property bool exists: mode.id !== undefined
    readonly property bool on: exists && ShellSettings.activeFocusId === focusId
    function set(option, value) { ShellSettings.setFocusOption(focusId, option, value) }

    Text {
        visible: !pane.exists
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("This Focus doesn\u2019t exist any more.")
        font: Tokens.bodyFont
        color: Tokens.labelSecondary
    }
    Column {
        visible: pane.exists
        width: parent.width
        spacing: Tokens.settingsGroupGap

        Group {
            SettingRow {
                minHeight: Tokens.focusHeroHeight
                label: pane.mode.name || ""
                detail: pane.on ? qsTr("On now. Notifications wait in Notification Center unless you allow the app below.") : ""
                icon: pane.mode.icon || "star"
                iconColor: pane.mode.color || "blue"
                iconSizeOverride: Tokens.settingsHeroCardIcon + 10
                Switch { objectName: "focusOn"; checked: pane.on; onToggled: (v) => ShellSettings.setActiveFocus(v ? pane.focusId : "") }
            }
        }
        FocusApps { focusId: pane.focusId }

        SectionHeader { text: qsTr("Set a Schedule") }
        Group {
            SettingRow {
                label: qsTr("Turn on automatically")
                Switch { objectName: "focusSchedule"; checked: !!pane.mode.scheduleEnabled; onToggled: (v) => pane.set("scheduleEnabled", v) }
            }
            SettingRow {
                label: qsTr("From")
                enabled: !!pane.mode.scheduleEnabled
                PopupButton { objectName: "focusFrom"; options: Panes.hours(pane.mode.from, Qt.locale().timeFormat(Locale.ShortFormat)); value: pane.mode.from; onActivated: (v) => pane.set("from", v) }
            }
            SettingRow {
                label: qsTr("To")
                enabled: !!pane.mode.scheduleEnabled
                PopupButton { objectName: "focusTo"; options: Panes.hours(pane.mode.to, Qt.locale().timeFormat(Locale.ShortFormat)); value: pane.mode.to; onActivated: (v) => pane.set("to", v) }
            }
            SettingRow {
                label: qsTr("Days")
                enabled: !!pane.mode.scheduleEnabled
                Row {
                    spacing: Tokens.focusDayGap
                    Repeater {
                        model: 7
                        Rectangle {
                            id: day
                            required property int index
                            readonly property int iso: (Qt.locale().firstDayOfWeek + 6 + index) % 7 + 1   // Monday = 1
                            readonly property bool chosen: (pane.mode.days || "").includes(String(iso))
                            objectName: "focusDay" + iso
                            width: Tokens.focusDay; height: width; radius: width / 2
                            color: chosen ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.settingsControl
                            Text {
                                anchors.centerIn: parent
                                text: Qt.locale().dayName(day.iso % 7, Locale.ShortFormat).charAt(0)
                                font: Tokens.subheadlineStyleFont
                                color: day.chosen ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
                            }
                            TapHandler {   // the last day stays: a schedule without days would never run
                                onTapped: pane.set("days", day.chosen ? pane.mode.days.replace(String(day.iso), "") : pane.mode.days + day.iso)
                            }
                        }
                    }
                }
            }
        }
        FooterButtons {
            PushButton { objectName: "focusEdit"; text: qsTr("Edit Name and Icon\u2026"); onClicked: { edit.name = pane.mode.name; edit.icon = pane.mode.icon; edit.color = pane.mode.color; edit.open = true; look.focusName() } }
            PushButton { objectName: "focusDelete"; text: qsTr("Delete Focus\u2026"); onClicked: remove.open = true }
        }
    }
    PaneSheet {
        id: edit
        property string name
        property string icon: "star"
        property string color: "blue"
        title: qsTr("Edit Focus")
        acceptEnabled: name.trim() !== ""
        onAccepted: {
            pane.set("name", name); pane.set("icon", icon); pane.set("color", color)
            open = false
        }
        FocusLook {
            id: look
            name: edit.name; icon: edit.icon; color: edit.color
            onNameEdited: (n) => edit.name = n
            onIconPicked: (i) => edit.icon = i
            onColorPicked: (c) => edit.color = c
            onAccepted: if (edit.acceptEnabled) edit.accepted()
        }
    }
    PaneSheet {
        id: remove
        title: qsTr("Delete \u201c%1\u201d?").arg(pane.mode.name || "")
        message: qsTr("Its schedule and allowed apps go with it.")
        acceptText: qsTr("Delete")
        destructive: true
        onAccepted: { open = false; const id = pane.focusId; pane.navigate("focus"); ShellSettings.removeFocus(id) }
    }
}
