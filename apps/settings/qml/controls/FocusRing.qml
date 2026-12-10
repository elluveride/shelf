import QtQuick
import ShelfKit

// macOS keyboard focus ring: an accent-tinted outline hugging the control's shape, shown only while the target
// has active focus (Tab navigation). radius < 0 means a capsule.
Rectangle {
    property Item target
    property real targetRadius: -1
    visible: !!target && target.activeFocus
    anchors.fill: parent
    anchors.margins: -Tokens.settingsFocusRing
    radius: targetRadius < 0 ? height / 2 : targetRadius + Tokens.settingsFocusRing
    color: "transparent"
    border.width: Tokens.settingsFocusRing
    border.color: Qt.rgba(Tokens.accent.r, Tokens.accent.g, Tokens.accent.b, Tokens.settingsFocusRingAlpha)
}
