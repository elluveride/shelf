import QtQuick
import ShelfKit
import ShelfSettings

// Notifications: Shelf's notification server has no per-app settings yet, so these are shown disabled.
StaticPane {
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    sections: [
        { header: qsTr("Notification Center"), rows: [
            { label: qsTr("Show previews"), kind: "popup", value: qsTr("When Unlocked") },
            { label: qsTr("Allow notifications when the display is sleeping"), kind: "switch", on: false },
            { label: qsTr("Allow notifications when the screen is locked"), kind: "switch", on: true },
            { label: qsTr("Allow notifications when mirroring or sharing the display"), kind: "switch", on: false } ] },
        { header: qsTr("Application Notifications"), rows: [
            { label: qsTr("Banners, sounds and badges"), detail: qsTr("Every app may notify; Do Not Disturb lives in Control Center."), kind: "text", value: qsTr("Allowed") } ] }
    ]
}
