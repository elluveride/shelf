import QtQuick
import ShelfKit

// Golden Gate slider module: title, thin track (no knob) between two symbols (ref 02, 04).
Item {
    id: m
    anchors.fill: parent
    property string title
    property string leading
    property string trailing
    property string button
    property real value: 0.5
    property color ink
    property color ink2
    signal moved(real v)

    Text { x: 16; y: 8; text: m.title; font: Tokens.bodyStyleEmphasizedFont; color: m.ink }
    SFSymbol { id: lead; x: 14; y: 35; name: m.leading; pointSize: 11; color: m.ink }
    Item {
        id: track
        anchors { left: lead.right; leftMargin: 8; right: trail.left; rightMargin: 8; verticalCenter: lead.verticalCenter }
        height: 22
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width; height: 4; radius: 2
            color: Qt.rgba(m.ink.r, m.ink.g, m.ink.b, 0.22)
            Rectangle { width: parent.width * Math.max(0, Math.min(1, m.value)); height: parent.height; radius: 2; color: m.ink }
        }
        MouseArea {
            anchors.fill: parent
            function set(x) { m.moved(Math.max(0, Math.min(1, x / width))) }
            onPressed: (e) => set(e.x)
            onPositionChanged: (e) => set(e.x)
        }
    }
    SFSymbol {
        id: trail
        anchors { right: btn.visible ? btn.left : parent.right; rightMargin: 12; verticalCenter: lead.verticalCenter }
        name: m.trailing; pointSize: 13; color: m.ink
    }
    Rectangle {
        id: btn
        visible: !!m.button
        anchors { right: parent.right; rightMargin: 12; verticalCenter: lead.verticalCenter }
        width: visible ? 26 : 0; height: 26; radius: 13
        color: "white"
        SFSymbol { anchors.centerIn: parent; name: m.button || "airplayaudio"; pointSize: 12; color: Tokens.accent }
    }
}
