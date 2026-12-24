import QtQuick

// A sheet inside a window (macOS: a panel that belongs to the window it opens over): fills its parent and takes every
// click while it's open. Put the panel's contents inside; the panel is as big as they are. As in macOS 27
// (SPEC-desktop-motion.md 6) the panel comes down a little while it fades in and the window behind darkens more slowly;
// an `alert` zooms in instead. Both fade out in place.
//   Sheet { id: s; panelWidth: 480; panelHeight: col.height; panelY: 72; onDismissed: s.open = false; Column { id: col } }
// Keep state changes on `open`; `shown` stays true until the close fade has finished.
Item {
    id: sheet
    property bool open: false
    readonly property bool shown: open || p > 0 || dim > 0
    property bool alert: false             // a question ("Forget this device?"), not a form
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

    property real p: 0                     // the panel's opacity
    property real dim: 0                   // share of the scrim
    // closed while it still opens, the panel fades where it is and at the size it has
    property real zoom: 1
    property real drop: 0                  // how far above its place the panel still is
    visible: shown
    onOpenChanged: { shield(open); if (open) enter(); else { into.stop(); out.restart() } }
    Component.onCompleted: if (open) { shield(true); enter() }
    Component.onDestruction: shield(false)

    // A TapHandler hears every press at its place, also one that something above it has taken: a click on a row of the sheet
    // chose the sidebar's row under it, too. While the sheet is open, the pointer finds nothing in what lies behind.
    property var shielded: []
    readonly property QtObject nowhere: QtObject { function contains(point: point): bool { return false } }
    function shield(on) {
        for (const s of shielded) if (s.item) { s.item.clip = s.clip; s.item.containmentMask = null }
        const behind = []
        if (on && parent) {
            const all = parent.children
            let above = false
            for (let i = 0; i < all.length; ++i) {
                const c = all[i]
                if (c === sheet) { above = true; continue }
                if (c.z > sheet.z || (above && c.z === sheet.z) || c.containmentMask) continue
                behind.push({ item: c, clip: c.clip })
                c.clip = true
                c.containmentMask = nowhere
            }
        }
        shielded = behind
    }
    function enter() {
        out.stop()
        if (p <= 0) {
            zoom = alert ? Tokens.alertScaleFrom : 1
            drop = alert ? 0 : Tokens.sheetDrop
        }
        into.restart()
    }
    ParallelAnimation {
        id: into
        MotionAnimation { target: sheet; property: "p"; to: 1; role: sheet.alert ? "alertFade" : "sheetFade"; curve: "linear" }
        MotionAnimation { target: sheet; property: "dim"; to: 1; role: "sheetScrim"; curve: "linear" }
        MotionAnimation { target: sheet; property: "zoom"; to: 1; role: "alertZoom"; curve: "alertZoom" }
        MotionAnimation { target: sheet; property: "drop"; to: 0; role: "sheetIn"; curve: "easeInOut" }
    }
    ParallelAnimation {
        id: out
        MotionAnimation { target: sheet; property: "p"; to: 0; role: "sheetScrim"; curve: "linear" }
        MotionAnimation { target: sheet; property: "dim"; to: 0; role: "sheetScrim"; curve: "linear" }
    }

    Rectangle { anchors.fill: parent; visible: sheet.scrim > 0; color: "black"; opacity: sheet.scrim * sheet.dim }
    MouseArea { anchors.fill: parent; enabled: sheet.open; hoverEnabled: true; acceptedButtons: Qt.AllButtons
                onPressed: sheet.dismissed(); onWheel: (w) => w.accepted = true }
    Item {
        id: frame
        x: (sheet.width - width) / 2; y: sheet.panelY - sheet.drop
        width: sheet.panelWidth; height: sheet.panelHeight
        opacity: sheet.p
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
