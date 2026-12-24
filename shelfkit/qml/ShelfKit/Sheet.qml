import QtQuick

// A sheet inside a window (macOS: a panel that belongs to the window it opens over): fills its parent, zooms and
// fades its panel in with the spring, fades it out quickly, and takes every click while it's open. Put the panel's
// contents inside; the panel is as big as they are.
//   Sheet { id: s; panelWidth: 480; panelHeight: col.height; panelY: 72; onDismissed: s.open = false; Column { id: col } }
// Keep state changes on `open`; `shown` stays true until the close fade has finished.
Item {
    id: sheet
    property bool open: false
    readonly property bool shown: open || p > 0
    property real panelWidth: 480
    property real panelHeight: 200
    property real panelY: (height - panelHeight) / 2
    property real radius: Tokens.sheetRadius
    property color color: Tokens.finderSheet
    property color borderColor: Tokens.finderCapsuleStroke
    property real scrim: 0                 // darkness of the window behind (0 = none)
    default property alias content: panel.data
    readonly property alias panel: panel
    signal dismissed()                     // clicked outside the panel

    property real p: 0
    visible: shown
    property real zoom: 1                  // of its own: closed while it still opens, the panel fades at the size it has
    onOpenChanged: { if (open) enter(); else { into.stop(); out.restart() } }
    Component.onCompleted: if (open) enter()
    function enter() {
        out.stop()
        if (p <= 0) zoom = Tokens.reduceMotion ? 1 : Tokens.appearScaleFrom
        into.restart()
    }
    ParallelAnimation {
        id: into
        MotionAnimation { target: sheet; property: "p"; to: 1; role: "appear" }
        MotionAnimation { target: sheet; property: "zoom"; to: 1; role: "appear" }
    }
    MotionAnimation { id: out; target: sheet; property: "p"; to: 0; role: "dismiss"; curve: "easeIn" }

    Rectangle { anchors.fill: parent; visible: sheet.scrim > 0; color: "black"; opacity: sheet.scrim * sheet.p }
    MouseArea { anchors.fill: parent; enabled: sheet.open; hoverEnabled: true; acceptedButtons: Qt.AllButtons
                onPressed: sheet.dismissed(); onWheel: (w) => w.accepted = true }
    Item {
        id: frame
        x: (sheet.width - width) / 2; y: sheet.panelY
        width: sheet.panelWidth; height: sheet.panelHeight
        opacity: sheet.p
        // closing only fades (macOS); reduce motion fades both ways
        scale: sheet.zoom
        MouseArea { anchors.fill: parent }   // clicks on the panel stay on it
        Rectangle { anchors { fill: parent; margins: -2; topMargin: 8 } radius: panel.radius + 2
                    color: Qt.rgba(0, 0, 0, Tokens.dark ? Tokens.sheetShadowDark : Tokens.sheetShadowLight) }
        Rectangle {
            id: panel
            anchors.fill: parent
            radius: sheet.radius
            color: Qt.tint(Tokens.finderContent, sheet.color)   // opaque: nothing blurs the window behind, so its
                                                               // icons and names showed through, sharp
            border.width: 1
            border.color: sheet.borderColor
        }
    }
}
