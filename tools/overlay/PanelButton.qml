import QtQuick
import ShelfKit

Rectangle {
    id: b
    property string text
    property string symbol
    property bool on: false
    property bool repeats: false
    signal used()
    implicitWidth: Math.max(28, label.implicitWidth + 18)
    implicitHeight: 24
    radius: height / 2
    color: on ? Tokens.accent : Qt.rgba(1, 1, 1, area.pressed ? 0.28 : area.containsMouse ? 0.2 : 0.13)
    Text { id: label; visible: b.symbol === ""; anchors.centerIn: parent; text: b.text; color: "white"; font: Tokens.subheadlineStyleFont }
    SFSymbol { visible: b.symbol !== ""; anchors.centerIn: parent; name: b.symbol; pointSize: 11; color: "white" }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onPressed: { b.used(); if (b.repeats) again.start() }
        onReleased: again.stop()
        onCanceled: again.stop()
    }
    Timer { id: again; interval: 350; repeat: true; onTriggered: { interval = 40; b.used() } onRunningChanged: if (!running) interval = 350 }
}
