import QtQuick
import ShelfKit

// Wide toggle module: icon circle (white with accent glyph when on) + title/subtitle.
Item {
    id: m
    anchors.fill: parent
    property string symbol
    property string title
    property string subtitle
    property bool on: false
    property color ink
    property color ink2
    signal toggled()

    Rectangle {
        id: circle
        anchors { left: parent.left; leftMargin: (parent.height - width) / 2; verticalCenter: parent.verticalCenter }
        width: Tokens.controlCenterIconCircle; height: width; radius: width / 2
        color: m.on ? "white" : Qt.rgba(1, 1, 1, 0.18)
        SFSymbol { anchors.centerIn: parent; name: m.symbol; pointSize: 15; color: m.on ? Tokens.accent : m.ink }
        MouseArea { anchors.fill: parent; onClicked: m.toggled() }
    }
    Column {
        anchors { left: circle.right; leftMargin: 9; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        Text { width: parent.width; text: m.title; font: Tokens.bodyStyleEmphasizedFont; color: m.ink; elide: Text.ElideRight }
        Text {
            width: parent.width; visible: !!m.subtitle; text: m.subtitle; wrapMode: Text.Wrap; maximumLineCount: 2
            font: Tokens.subheadlineStyleFont; color: m.ink2; elide: Text.ElideRight   // ref 04: secondary label, not accent
        }
    }
}
