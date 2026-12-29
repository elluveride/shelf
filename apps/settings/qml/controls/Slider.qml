import QtQuick
import QtQuick.Effects
import ShelfKit

// Golden Gate slider: thin track, accent fill up to a white capsule knob; optional tick dots and end labels.
// value 0..1; steps > 0 snaps. Emits moved(value) while dragging; the owner writes the setting.
Item {
    id: s
    property real value: 0
    property int steps: 0
    property var ticks: []          // tick dot positions 0..1
    property var labels: []         // [{ at: 0..1, text }] under the track
    property string leftIcon
    property string rightIcon
    signal moved(real value)
    signal released()                     // the drag ended (Night Shift stops its live preview)
    readonly property bool pressed: drag.pressed
    activeFocusOnTab: enabled
    function nudge(dir) {
        const st = steps > 0 ? 1 / steps : Tokens.settingsSliderKeyStep
        const v = Math.max(0, Math.min(1, value + dir * st))
        if (v !== value)
            moved(v)
    }
    Keys.onLeftPressed: nudge(-1)
    Keys.onRightPressed: nudge(1)

    readonly property real iconRoom: 23
    readonly property real trackX: leftIcon !== "" ? iconRoom : 0
    readonly property real trackW: width - trackX - (rightIcon !== "" ? iconRoom : 0)
    readonly property real knobW: Tokens.settingsSliderKnobWidth
    readonly property real knobH: Tokens.settingsSliderKnobHeight
    readonly property real knobX: trackX + (trackW - knobW) * Math.max(0, Math.min(1, value))
    implicitHeight: knobH + (labels.length ? 16 : (ticks.length ? 2 : 0))
    height: implicitHeight

    SFSymbol {
        visible: s.leftIcon !== ""
        name: s.leftIcon; pointSize: 12; color: Tokens.labelSecondary
        anchors.verticalCenter: track.verticalCenter
    }
    SFSymbol {
        visible: s.rightIcon !== ""
        name: s.rightIcon; pointSize: 12; color: Tokens.labelSecondary
        anchors.verticalCenter: track.verticalCenter
        anchors.right: parent.right
    }
    Rectangle {
        id: track
        x: s.trackX; y: (s.knobH - height) / 2
        width: s.trackW; height: Tokens.settingsSliderTrack
        radius: height / 2
        color: Tokens.settingsControl
        Rectangle {
            width: s.knobX - s.trackX + s.knobW / 2
            height: parent.height; radius: parent.radius
            color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
            visible: s.enabled
        }
    }
    Repeater {
        model: s.ticks
        Rectangle {
            required property real modelData
            width: 2; height: 2; radius: 1
            color: Tokens.labelTertiary
            x: s.trackX + s.knobW / 2 + (s.trackW - s.knobW) * modelData - 1
            y: s.knobH - 2
        }
    }
    Repeater {
        id: marks
        model: s.labels
        Text {
            required property var modelData
            required property int index
            readonly property Item before: index > 0 ? marks.itemAt(index - 1) : null
            text: modelData.text
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
            y: s.knobH + 3
            x: modelData.at <= 0 ? s.trackX : modelData.at >= 1 ? s.trackX + s.trackW - width
               : Math.max(before ? before.x + before.width + Tokens.settingsSliderLabelGap : 0,   // a wide font: beside, not over
                          s.trackX + s.knobW / 2 + (s.trackW - s.knobW) * modelData.at - width / 2)
        }
    }
    RectangularShadow {   // the glass knob's soft drop shadow
        anchors.fill: knob
        offset.y: Tokens.settingsSliderKnobShadowY
        radius: knob.radius
        blur: Tokens.settingsSliderKnobShadowBlur
        color: Tokens.settingsKnobShadow
    }
    Rectangle {
        id: knob
        x: s.knobX; y: 0
        width: s.knobW; height: s.knobH
        radius: height / 2
        color: Tokens.settingsKnob
        border.width: 1
        border.color: Tokens.settingsKnobStroke
        FocusRing { target: s }
    }

    MouseArea {
        id: drag
        anchors.fill: parent
        enabled: s.enabled
        preventStealing: true
        onReleased: s.released()
        function update(mx) {
            let v = (mx - s.trackX - s.knobW / 2) / Math.max(1, s.trackW - s.knobW)
            v = Math.max(0, Math.min(1, v))
            if (s.steps > 0)
                v = Math.round(v * s.steps) / s.steps
            if (v !== s.value)
                s.moved(v)
        }
        onPressed: (m) => update(m.x)
        onPositionChanged: (m) => { if (pressed) update(m.x) }
    }
}
