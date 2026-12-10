import QtQuick
import ShelfKit
import ShelfSettings

// Mouse (Golden Gate): tracking speed, natural scrolling and the secondary-click side are KWin's libinput settings
// for every connected mouse (applied at once over D-Bus; KWin saves them in kcminputrc).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    property string tab: "point"
    readonly property var m: InputDevices.mouse
    readonly property bool usable: InputDevices.hasMouse
    Component.onCompleted: InputDevices.refresh()

    DeviceArt { kind: "mouse" }
    Segmented {
        segments: [{ value: "point", text: qsTr("Point & Click") },
                   { value: "gestures", text: qsTr("More Gestures"), reason: qsTr("Mice on Linux have no swipe gestures (that's a Magic Mouse feature).") }]
        value: pane.tab
        onActivated: (v) => pane.tab = v
    }
    Group {
        SettingRow {
            label: qsTr("Tracking speed")
            enabled: pane.usable && !!pane.m.supportsPointerAcceleration
            alignTop: true
            Slider {
                width: 248
                value: ((pane.m.pointerAcceleration || 0) + 1) / 2
                ticks: [0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1]
                labels: [{ at: 0, text: qsTr("Slow") }, { at: 1, text: qsTr("Fast") }]
                onMoved: (v) => InputDevices.setMouse("pointerAcceleration", Math.round((v * 2 - 1) * 100) / 100)
            }
        }
        SettingRow {
            label: qsTr("Natural scrolling")
            detail: qsTr("Content tracks finger movement")
            enabled: pane.usable && !!pane.m.supportsNaturalScroll
            Switch { checked: !!pane.m.naturalScroll; onToggled: (v) => InputDevices.setMouse("naturalScroll", v) }
        }
        SettingRow {
            label: qsTr("Secondary click")
            enabled: pane.usable && !!pane.m.supportsLeftHanded
            PopupButton {
                options: [{ value: false, text: qsTr("Click Right Side") }, { value: true, text: qsTr("Click Left Side") }]
                value: !!pane.m.leftHanded
                onActivated: (v) => InputDevices.setMouse("leftHanded", v)
            }
        }
        TipRow {
            label: qsTr("Smart zoom")
            detail: qsTr("Double-tap with One Finger")
            reason: qsTr("Needs a touch-surface mouse (Magic Mouse); libinput reports none.")
            Switch { checked: false }
        }
    }
    Text {
        visible: !pane.usable
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: InputDevices.available ? qsTr("No mouse is connected.") : qsTr("KWin isn't answering, so mouse settings can't be read.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
    Row {
        anchors.right: parent.right
        spacing: 8
        PushButton { text: qsTr("Advanced…"); onClicked: pane.navigate("mouse/advanced") }
        PushButton { text: qsTr("Set Up Bluetooth Mouse…"); onClicked: pane.navigate("bluetooth") }
    }
}
