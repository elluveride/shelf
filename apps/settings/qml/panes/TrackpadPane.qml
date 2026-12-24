import QtQuick
import ShelfKit
import ShelfSettings

// Trackpad (Golden Gate; listed only when KWin reports a touchpad): libinput settings for every touchpad, applied
// over KWin's D-Bus and saved by KWin.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    property string tab: "point"
    readonly property var t: InputDevices.touchpad
    readonly property bool usable: InputDevices.hasTouchpad
    Component.onCompleted: InputDevices.refresh()

    Group {
        visible: !pane.usable
        SettingRow {
            objectName: "noTrackpad"
            label: InputDevices.available ? qsTr("No Trackpad") : qsTr("Trackpad settings can't be read right now.")
            detail: InputDevices.available ? qsTr("No trackpad is connected. These settings work once there is one.") : ""
        }
    }
    DeviceArt { kind: "trackpad" }
    Segmented {
        segments: [{ value: "point", text: qsTr("Point & Click") }, { value: "scroll", text: qsTr("Scroll & Zoom") },
                   { value: "gestures", text: qsTr("More Gestures"), reason: qsTr("The gestures for Mission Control and Spaces always work; they can't be changed here yet.") }]
        value: pane.tab
        onActivated: (v) => pane.tab = v
    }
    Group {
        visible: pane.tab === "point"
        SettingRow {
            label: qsTr("Tracking speed")
            enabled: pane.usable && !!pane.t.supportsPointerAcceleration
            alignTop: true
            Slider {
                width: 248
                value: ((pane.t.pointerAcceleration || 0) + 1) / 2
                ticks: [0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1]
                labels: [{ at: 0, text: qsTr("Slow") }, { at: 1, text: qsTr("Fast") }]
                onMoved: (v) => InputDevices.setTouchpad("pointerAcceleration", Math.round((v * 2 - 1) * 100) / 100)
            }
        }
        TipRow {
            label: qsTr("Look up & data detectors")
            detail: qsTr("Tap with three fingers")
            reason: qsTr("Shelf has no system-wide Look Up.")
            Switch { checked: false }
        }
        SettingRow {
            label: qsTr("Secondary click")
            enabled: pane.usable && (!!pane.t.supportsClickMethodClickfinger || !!pane.t.supportsClickMethodAreas)
            PopupButton {
                options: [{ value: "fingers", text: qsTr("Click with Two Fingers") },
                          { value: "corner", text: qsTr("Click in Bottom Right Corner") }]
                value: pane.t.clickMethodAreas && !pane.t.clickMethodClickfinger ? "corner" : "fingers"
                onActivated: (v) => {
                    InputDevices.setTouchpad("clickMethodClickfinger", v === "fingers")
                    InputDevices.setTouchpad("clickMethodAreas", v === "corner")
                }
            }
        }
        SettingRow {
            label: qsTr("Tap to click")
            detail: qsTr("Tap with one finger")
            enabled: pane.usable && pane.t.tapFingerCount !== 0
            Switch { checked: !!pane.t.tapToClick; onToggled: (v) => InputDevices.setTouchpad("tapToClick", v) }
        }
    }
    Group {
        visible: pane.tab === "scroll"
        SettingRow {
            label: qsTr("Natural scrolling")
            detail: qsTr("Content tracks finger movement")
            enabled: pane.usable && !!pane.t.supportsNaturalScroll
            Switch { checked: !!pane.t.naturalScroll; onToggled: (v) => InputDevices.setTouchpad("naturalScroll", v) }
        }
        SettingRow {
            label: qsTr("Ignore trackpad while typing")
            enabled: pane.usable && !!pane.t.supportsDisableWhileTyping
            Switch { checked: !!pane.t.disableWhileTyping; onToggled: (v) => InputDevices.setTouchpad("disableWhileTyping", v) }
        }
        TipRow {
            label: qsTr("Smart zoom")
            detail: qsTr("Double-tap with two fingers")
            reason: qsTr("Shelf has no smart zoom gesture yet.")
            Switch { checked: false }
        }
    }
    Text {
        visible: !pane.usable
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("No trackpad is connected.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
    }
    Row {
        anchors.right: parent.right
        PushButton { text: qsTr("Set Up Bluetooth Trackpad…"); onClicked: pane.navigate("bluetooth") }
    }
}
