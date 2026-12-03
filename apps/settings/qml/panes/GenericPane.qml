import QtQuick
import ShelfKit
import ShelfSettings

// Panes whose settings Shelf can't apply yet: laid out like macOS, every control disabled.
StaticPane {
    id: generic
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    readonly property var table: ({
        "accessibility": [
            { header: qsTr("Vision"), rows: [
                { label: qsTr("VoiceOver"), kind: "switch", on: false },
                { label: qsTr("Zoom"), kind: "switch", on: false },
                { label: qsTr("Display"), detail: qsTr("Reduce motion, reduce transparency, increase contrast"), kind: "popup", value: qsTr("Default") } ] },
            { header: qsTr("Motor"), rows: [
                { label: qsTr("Pointer Control"), kind: "popup", value: qsTr("Default") },
                { label: qsTr("Keyboard"), kind: "popup", value: qsTr("Default") } ] } ],
        "spotlight": [
            { rows: [
                { label: qsTr("Search results"), detail: qsTr("Apps, files, calculator and settings are always searched."), kind: "text", value: qsTr("All") },
                { label: qsTr("Help Apple improve Search"), kind: "switch", on: false } ] } ],
        "focus": [
            { rows: [
                { label: qsTr("Do Not Disturb"), detail: qsTr("Turn it on or off from Control Center."), kind: "switch", on: false },
                { label: qsTr("Sleep"), kind: "switch", on: false },
                { label: qsTr("Share across devices"), kind: "switch", on: false } ] } ],
        "lock-screen": [
            { rows: [
                { label: qsTr("Start Screen Saver when inactive"), kind: "popup", value: qsTr("Never") },
                { label: qsTr("Turn display off when inactive"), kind: "popup", value: qsTr("For 10 minutes") },
                { label: qsTr("Require password after screen saver begins or display is turned off"), kind: "popup", value: qsTr("Immediately") } ] },
            { header: qsTr("When Switching User"), rows: [
                { label: qsTr("Login window shows"), kind: "popup", value: qsTr("List of users") },
                { label: qsTr("Show the Sleep, Restart, and Shut Down buttons"), kind: "switch", on: true } ] } ],
        "privacy": [
            { header: qsTr("Privacy"), rows: [
                { label: qsTr("Location Services"), kind: "popup", value: qsTr("Off") },
                { label: qsTr("Camera"), kind: "popup", value: qsTr("Ask") },
                { label: qsTr("Microphone"), kind: "popup", value: qsTr("Ask") } ] },
            { header: qsTr("Security"), rows: [
                { label: qsTr("Allow applications from"), kind: "popup", value: qsTr("Arch Linux repositories") } ] } ],
        "users": [
            { rows: [
                { label: SystemInfo.userName, detail: SystemInfo.loginName, kind: "text", value: qsTr("Local account") },
                { label: qsTr("Automatically log in as"), kind: "popup", value: qsTr("Off") } ] } ]
    })
    sections: table[paneId] || []
}
