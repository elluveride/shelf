import QtQuick
import ShelfKit

// Golden Gate switch: wide capsule track (accent when on), white capsule knob.
Item {
    id: sw
    property bool checked: false
    signal toggled(bool checked)
    implicitWidth: Tokens.settingsSwitchWidth
    implicitHeight: Tokens.settingsSwitchHeight
    width: implicitWidth; height: implicitHeight

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: sw.checked ? Tokens.accent : Tokens.settingsControl
        Behavior on color { ColorAnimation { duration: Tokens.popoverDuration } }
    }
    Rectangle {
        readonly property real inset: (sw.height - height) / 2
        width: Tokens.settingsSwitchKnobWidth
        height: Tokens.settingsSwitchKnobHeight
        radius: height / 2
        y: inset
        x: sw.checked ? sw.width - width - inset : inset
        color: Tokens.settingsKnob
        border.width: 1
        border.color: Qt.rgba(0, 0, 0, 0.06)
        Behavior on x { NumberAnimation { duration: Tokens.popoverDuration; easing.type: Easing.OutCubic } }
    }
    TapHandler {
        enabled: sw.enabled
        onTapped: sw.toggled(!sw.checked)
    }
}
