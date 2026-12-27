import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// Empty Trash confirmation (Cmd+Shift+Delete; ref 27-Golden-Gate-Finder-Empty-Trash.png): a centred alert with the
// app icon, bold question, "You can't undo this action." and Cancel / Empty Trash capsules. Also Finder's other
// alerts (a failed file operation: message + OK only), through the properties below.
Window {
    id: alert
    property string message: "Are you sure you want to permanently erase the items in the Trash?"
    property string info: "You can\u2019t undo this action."
    property string okText: "Empty Trash"
    property string cancelText: "Cancel"
    property var action: () => FileOps.emptyTrash()
    readonly property bool erases: cancelText !== ""   // then Return is Cancel: only a click or Space on the button deletes
    width: Tokens.finderAlertWidth
    height: body.implicitHeight
    flags: Qt.Dialog | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: okText === "Empty Trash" ? "Empty Trash" : "Finder"
    x: (Screen.width - width) / 2
    y: (Screen.height - height) / 2 - 60

    function confirm() {
        if (action) action()
        alert.close()
    }
    Shortcut { sequences: ["Escape", "Meta+."]; onActivated: alert.close() }
    Shortcut { sequences: ["Return", "Enter"]; onActivated: alert.erases ? alert.close() : alert.confirm() }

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
                text: alert.message
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Text {
                visible: text !== ""
                width: parent.width
                text: alert.info
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: 2 }
            Row {
                spacing: 8
                Rectangle {
                    visible: alert.cancelText !== ""
                    width: (col.width - 8) / 2; height: Tokens.finderAlertButtonHeight
                    radius: height / 2
                    color: Window.active ? Tokens.accent : Tokens.settingsControl
                    Text { anchors.centerIn: parent; text: alert.cancelText; font: Tokens.bodyFont; color: Window.active ? "white" : Tokens.labelPrimary }
                    TapHandler { onTapped: alert.close() }
                }
                Rectangle {
                    width: alert.cancelText !== "" ? (col.width - 8) / 2 : col.width; height: Tokens.finderAlertButtonHeight
                    radius: height / 2
                    color: alert.erases || !Window.active ? Tokens.settingsControl : Tokens.accent
                    Text { anchors.centerIn: parent; text: alert.okText; font: Tokens.bodyFont; color: alert.erases ? Tokens.portalDialogError : Window.active ? "white" : Tokens.labelPrimary }
                    TapHandler { onTapped: alert.confirm() }
                }
            }
        }
    }
}
