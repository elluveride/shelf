import QtQuick
import ShelfKit

// The clear button next to a Notification Center header (macOS): a light ⊗ disc that widens into a "Clear All"
// capsule while hovered, growing to the left from its right edge (anchor it by its right side).
Item {
    id: cb
    property string label: qsTr("Clear All")
    signal clicked()
    property bool isTile: false   // glass of its own (NotificationCenter.syncBlur)
    readonly property bool hovered: hh.hovered
    height: Tokens.notificationCenterClearButton
    width: hh.hovered ? Math.max(height, lbl.implicitWidth + 2 * Tokens.notificationCenterClearPadding) : height
    Behavior on width { MotionAnimation { role: "popover"; curve: "easeOut" } }
    clip: true

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: hh.hovered ? Tokens.notificationClearFillHover : Tokens.notificationClearFill
    }
    SFSymbol {
        anchors.centerIn: parent
        opacity: hh.hovered ? 0 : 1
        name: "xmark"
        pointSize: Tokens.notificationCenterClearGlyph
        color: Tokens.notificationClearInk
    }
    Text {
        id: lbl
        anchors.centerIn: parent
        opacity: hh.hovered ? 1 : 0
        text: cb.label
        font: Tokens.subheadlineStyleEmphasizedFont
        color: Tokens.notificationClearInk
    }
    HoverHandler { id: hh; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: cb.clicked() }
}
