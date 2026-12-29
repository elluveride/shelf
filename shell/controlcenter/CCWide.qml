import QtQuick
import ShelfKit

// Wide toggle module: 36 pt icon circle (ON: white with an accent glyph; OFF: black 25% with a white glyph) and a
// white title/subtitle (Golden Gate keeps white ink in light mode too; the subtitle isn't dimmed).
Item {
    id: m
    anchors.fill: parent
    property string symbol
    property string title
    property string subtitle
    property bool on: false
    property int titleLines: 1   // generic controls (Recognize Music) wrap their title instead of eliding
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabel
    property bool hasDetail: false   // the label area opens the module's detail (Wi-Fi networks, Bluetooth devices)
    property real glyph: Tokens.controlCenterWideGlyph
    signal toggled()
    signal detailRequested()

    Rectangle {
        id: circle
        anchors { left: parent.left; leftMargin: Tokens.controlCenterWideIconInset; verticalCenter: parent.verticalCenter }
        width: Tokens.controlCenterIconCircle; height: width; radius: width / 2
        color: m.on ? "white" : Tokens.ccOffCircle
        SFSymbol { anchors.centerIn: parent; name: m.symbol; pointSize: m.glyph; color: m.on ? Tokens.accent : m.ink }
        MouseArea { anchors.fill: parent; onClicked: m.toggled() }
    }
    MouseArea {   // everything right of the icon circle
        anchors { left: circle.right; right: parent.right; top: parent.top; bottom: parent.bottom }
        enabled: m.hasDetail
        onClicked: m.detailRequested()
    }
    Column {
        anchors { left: circle.right; leftMargin: Tokens.controlCenterWideTitleGap; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter; verticalCenterOffset: sub.visible ? -1 : 1 }
        Text { width: parent.width; text: m.title; font: Tokens.ccTitleFont; color: m.ink; elide: Text.ElideRight; wrapMode: m.titleLines > 1 ? Text.Wrap : Text.NoWrap; maximumLineCount: m.titleLines }
        Text {
            id: sub
            width: parent.width; visible: !!m.subtitle; text: m.subtitle; wrapMode: Text.Wrap; maximumLineCount: 2
            font: Tokens.ccSubtitleFont; color: m.ink2; elide: Text.ElideRight   // 12 pt, 13.5 pt pitch
            lineHeightMode: Text.FixedHeight; lineHeight: Tokens.controlCenterSubtitleLineHeight
        }
    }
}
