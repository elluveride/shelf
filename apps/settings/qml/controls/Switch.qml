import QtQuick
import ShelfKit

// Golden Gate switch: wide capsule track (accent when on), white capsule knob. `large` is the 44x20 pt switch that
// macOS puts in a pane's header row (Wi-Fi, Bluetooth); every other row uses the 36x16 pt one.
// Space toggles it when it has keyboard focus (Tab navigation).
Item {
    id: sw
    property bool checked: false
    property bool large: false
    property color offColor: Tokens.settingsControl
    signal toggled(bool checked)
    implicitWidth: large ? Tokens.settingsSwitchLargeWidth : Tokens.settingsSwitchWidth
    implicitHeight: large ? Tokens.settingsSwitchLargeHeight : Tokens.settingsSwitchHeight
    width: implicitWidth; height: implicitHeight
    activeFocusOnTab: enabled
    Keys.onSpacePressed: sw.toggled(!sw.checked)

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: !sw.checked ? sw.offColor : Window.active ? Tokens.accent : Tokens.controlAccentInactive
        Behavior on color { MotionColorAnimation { role: "control" } }
    }
    FocusRing { target: sw }
    Rectangle {
        readonly property real inset: (sw.height - height) / 2
        width: sw.large ? Tokens.settingsSwitchLargeKnobWidth : Tokens.settingsSwitchKnobWidth
        height: sw.large ? Tokens.settingsSwitchLargeKnobHeight : Tokens.settingsSwitchKnobHeight
        radius: height / 2
        y: inset
        x: sw.checked ? sw.width - width - inset : inset
        color: Tokens.settingsKnob
        border.width: 1
        border.color: Tokens.settingsKnobStroke
        Behavior on x { MotionAnimation { role: "control"; curve: "easeOut" } }
    }
    TapHandler {
        gesturePolicy: TapHandler.ReleaseWithinBounds
        enabled: sw.enabled
        onTapped: sw.toggled(!sw.checked)
    }
}
