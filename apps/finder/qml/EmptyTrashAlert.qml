import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// Empty Trash confirmation (Cmd+Shift+Delete; ref 27-Golden-Gate-Finder-Empty-Trash.png): a centred alert with the
// app icon, bold question, "You can't undo this action." and Cancel / Empty Trash capsules.
Window {
    id: alert
    width: Tokens.finderAlertWidth
    height: body.implicitHeight
    flags: Qt.Dialog | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: "Empty Trash"
    x: (Screen.width - width) / 2
    y: (Screen.height - height) / 2 - 60

    function confirm() {
        FileOps.emptyTrash()
        alert.close()
    }
    Shortcut { sequences: ["Escape", "Meta+."]; onActivated: alert.close() }
    Shortcut { sequences: ["Return", "Enter"]; onActivated: alert.confirm() }

    Rectangle {
        id: body
        anchors.fill: parent
        implicitHeight: col.implicitHeight + 32
        radius: 24
        color: Tokens.finderPanel
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
        Column {
            id: col
            x: 16; y: 16
            width: parent.width - 32
            spacing: 10
            AppIcon { name: "finder"; size: Tokens.finderAlertIcon }
            Text {
                width: parent.width
                text: "Are you sure you want to permanently erase the items in the Trash?"
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Text {
                width: parent.width
                text: "You can\u2019t undo this action."
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: 2 }
            Row {
                spacing: 8
                Rectangle {
                    width: (col.width - 8) / 2; height: Tokens.finderAlertButtonHeight
                    radius: height / 2
                    color: Tokens.settingsControl
                    Text { anchors.centerIn: parent; text: "Cancel"; font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    TapHandler { onTapped: alert.close() }
                }
                Rectangle {
                    width: (col.width - 8) / 2; height: Tokens.finderAlertButtonHeight
                    radius: height / 2
                    color: Tokens.accent
                    Text { anchors.centerIn: parent; text: "Empty Trash"; font: Tokens.bodyFont; color: "white" }
                    TapHandler { onTapped: alert.confirm() }
                }
            }
        }
    }
}
