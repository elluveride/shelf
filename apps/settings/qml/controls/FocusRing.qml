import QtQuick
import ShelfKit

// macOS keyboard focus ring: an accent-tinted outline hugging the control's shape, shown only while the target
// has active focus (Tab navigation). It starts a little further out and closes in on the control. radius < 0 means a capsule.
Rectangle {
    id: ring
    property Item target
    property real targetRadius: -1
    property real out: Tokens.settingsFocusRing
    readonly property bool on: !!target && target.activeFocus
    visible: on
    onOnChanged: if (on && Tokens.focusRingDuration > 0) close.restart()
    MotionAnimation { id: close; target: ring; property: "out"; from: Tokens.settingsFocusRing + Tokens.settingsFocusRingFrom; to: Tokens.settingsFocusRing; role: "focusRing"; curve: "easeOut" }
    anchors.fill: parent
    anchors.margins: -out
    radius: targetRadius < 0 ? height / 2 : targetRadius + out
    color: "transparent"
    border.width: Tokens.settingsFocusRing
    border.color: Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, Tokens.settingsFocusRingAlpha)
}
