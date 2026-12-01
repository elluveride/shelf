import QtQuick
import ShelfKit
import ShelfShell

// Now Playing module. MPRIS wiring comes with the media backend; for now it shows "Not Playing".
Item {
    id: m
    anchors.fill: parent
    property color ink
    property color ink2
    Rectangle {
        x: 14; y: 14
        width: 40; height: 40; radius: 9
        color: Qt.rgba(1, 1, 1, 0.16)
    }
    Text {
        x: 14; anchors { bottom: controls.top; bottomMargin: 6 }
        text: "Not Playing"
        font: Tokens.bodyStyleEmphasizedFont
        color: m.ink
    }
    Row {
        id: controls
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 16 }
        spacing: 22
        SFSymbol { name: "backward.fill"; pointSize: 14; color: m.ink2 }
        SFSymbol { name: "play.fill"; pointSize: 18; color: m.ink; anchors.verticalCenter: parent.verticalCenter }
        SFSymbol { name: "forward.fill"; pointSize: 14; color: m.ink2 }
    }
}
