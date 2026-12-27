import QtQuick

// The chevron of a sidebar section's header: there while the pointer is on the header, or when the section is closed.
// Put it into the header's row, over all of it: a click anywhere on the header opens and closes the section.
Item {
    id: c
    property string title
    property bool open: true
    property real rightInset: 0
    property real centerY: height / 2
    signal toggled()
    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: open ? qsTr("Expanded") : qsTr("Collapsed")
    Accessible.onPressAction: c.toggled()
    HoverHandler { id: hover }
    TapHandler { onTapped: c.toggled() }
    SFSymbol {
        x: parent.width - width - c.rightInset; y: c.centerY - height / 2
        name: "chevron.right"; pointSize: Tokens.sidebarHeaderFont.pixelSize * 0.8; color: Tokens.labelSecondary
        rotation: c.open ? 90 : 0
        opacity: hover.hovered ? 1 : 0
        Behavior on rotation { MotionAnimation { role: "control"; curve: "easeOut" } }
        Behavior on opacity { MotionAnimation { role: "fade"; curve: "easeInOut" } }
    }
}
