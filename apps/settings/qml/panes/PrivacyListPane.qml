import QtQuick
import ShelfKit
import ShelfSettings

// Privacy & Security > Camera / Microphone / Location Services / Screen Recording / Background: every app the
// portal permission store has an answer for, with a switch that writes the store (xdg-desktop-portal checks it on the
// app's next request; a running app keeps a stream it already has).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

    readonly property string category: paneId.split("/")[1] || ""
    property var apps: Privacy.apps(category)
    Connections { target: Privacy; function onChanged() { pane.apps = Privacy.apps(pane.category) } }
    readonly property var info: {
        const cats = Privacy.categories
        for (let i = 0; i < cats.length; ++i)
            if (cats[i].id === category) return cats[i]
        return { title: "", symbol: "hand.raised.fill", tint: "blue" }
    }
    readonly property string blurb: ({
        location: qsTr("Allow the apps below to determine your location."),
        camera: qsTr("Allow the apps below to access your camera."),
        microphone: qsTr("Allow the apps below to access your microphone."),
        screenshot: qsTr("Allow the apps below to take screenshots of your screen without asking each time."),
        background: qsTr("Allow the apps below to keep running in the background after their windows close.")
    })[category] || ""

    Group {
        SettingRow {
            label: pane.info.title
            detail: pane.blurb
            icon: pane.info.symbol; iconColor: pane.info.tint
            minHeight: Tokens.settingsLinkRowHeight
        }
        Repeater {
            model: pane.apps
            SettingRow {
                id: appRow
                required property var modelData
                label: modelData.name
                detail: modelData.app !== "" && modelData.app !== modelData.name ? modelData.app : ""
                Switch {
                    checked: appRow.modelData.allowed
                    onToggled: (v) => Privacy.setAllowed(pane.category, appRow.modelData.app, v)
                }
            }
        }
        SettingRow {
            visible: pane.apps.length === 0
            label: qsTr("No apps have asked yet")
            labelColor: Tokens.labelSecondary
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Only sandboxed (Flatpak) apps ask through desktop portals. Apps installed with pacman aren't sandboxed and can use these resources directly.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
