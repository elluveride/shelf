import QtQuick
import ShelfKit
import ShelfSettings

// Menu Bar (Golden Gate merges Control Center's settings in here): background, the Control Gallery suggestions, and
// Menu Bar Controls, i.e. which status items the menu bar shows (ShellSettings.menuBarHidden, live). "Add Controls…"
// opens Control Center in edit mode with its controls gallery (org.shelf.Shell.EditControlCenter).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    Group {
        TipRow {
            label: qsTr("Automatically hide and show the menu bar")
            reason: qsTr("Shelf's menu bar always stays visible.")
            PopupButton { value: qsTr("Never") }
        }
        SettingRow {
            label: qsTr("Show menu bar background")
            Switch { checked: ShellSettings.menuBarBackground; onToggled: (v) => ShellSettings.menuBarBackground = v }
        }
        TipRow {
            label: qsTr("Recent documents, applications, and servers")
            reason: qsTr("The Apple menu has no Recent Items list yet.")
            PopupButton { value: "10" }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Show suggestions in Control Gallery")
            Switch { checked: ShellSettings.controlGallerySuggestions; onToggled: (v) => ShellSettings.controlGallerySuggestions = v }
        }
    }

    SectionHeader { text: qsTr("Menu Bar Controls") }
    Group {
        Item {
            width: parent.width
            height: blurb.height + addControls.height + 3 * Tokens.settingsGroupPadding
            Text {
                id: blurb
                x: Tokens.settingsGroupPadding; y: Tokens.settingsGroupPadding
                width: parent.width * 0.6
                text: qsTr("System controls can be configured to appear in both Control Center and the menu bar.")
                font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
            }
            PushButton {
                id: addControls
                x: Tokens.settingsGroupPadding
                anchors { top: blurb.bottom; topMargin: Tokens.settingsGroupPadding }
                text: qsTr("Add Controls…")
                onClicked: SystemInfo.run("gdbus", ["call", "--session", "--timeout", "3", "--dest", "org.shelf.Shell", "--object-path", "/Shell",
                                                    "--method", "org.shelf.Shell.EditControlCenter"], null)
            }
            Grid {   // Control Center thumbnail (decorative)
                anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding; verticalCenter: parent.verticalCenter }
                columns: 4; spacing: 3
                Repeater {
                    model: 12
                    Rectangle {
                        required property int index
                        width: index % 4 === 0 ? 30 : 12; height: 12; radius: 6
                        color: Tokens.settingsControl
                        visible: index % 4 !== 1
                    }
                }
            }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Clock"); icon: "clock"; iconColor: "grey"
            detail: qsTr("Always shown")
        }
        Repeater {
            model: [
                { id: "spotlight", label: qsTr("Spotlight"), icon: "magnifyingglass", tint: "grey" },
                { id: "wifi", label: qsTr("Wi-Fi"), icon: "wifi", tint: "blue" },
                { id: "battery", label: qsTr("Battery"), icon: "battery.100", tint: "green", battery: true },
                { id: "focus", label: qsTr("Focus"), icon: "moon.fill", tint: "indigo", focus: true },
                { id: "jarvis", label: qsTr("Jarvis"), icon: "jarvis", tint: "indigo" }
            ]
            SettingRow {
                id: control
                required property var modelData
                readonly property bool shown: !ShellSettings.menuBarHidden.includes(modelData.id)
                label: modelData.label; icon: modelData.icon; iconColor: modelData.tint
                detail: modelData.battery && !SystemInfo.hasBattery ? qsTr("Shown when this computer has a battery") : ""
                Text {
                    visible: !!control.modelData.focus
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Show When Active"); font: Tokens.bodyFont; color: Tokens.labelSecondary
                }
                Row {
                    visible: !!control.modelData.battery
                    spacing: 6
                    anchors.verticalCenter: parent.verticalCenter
                    Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Show percentage"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
                    CheckBox {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: ShellSettings.batteryPercentage
                        onToggled: (v) => ShellSettings.batteryPercentage = v
                    }
                }
                CheckBox {
                    anchors.verticalCenter: parent.verticalCenter
                    checked: control.shown
                    onToggled: (v) => ShellSettings.setMenuBarShown(control.modelData.id, v)
                }
            }
        }
    }
}
