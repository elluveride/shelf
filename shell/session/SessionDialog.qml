import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Restart / Shut Down / Log Out confirmation (macOS): a centred glass alert, default button on the right, and the
// action runs by itself after 60 s. Esc or Cancel aborts. ksmserver then asks apps to close.
Window {
    id: dlg
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-session"
    visible: false
    readonly property string action: ShellState.confirmSession
    property int remaining: 60
    readonly property var copy: ({
        restart: { q: "Are you sure you want to restart your computer now?", verb: "restart", button: "Restart" },
        shutdown: { q: "Are you sure you want to shut down your computer now?", verb: "shut down", button: "Shut Down" },
        logout: { q: "Are you sure you want to quit all applications and log out now?", verb: "log you out", button: "Log Out" },
        "empty-trash": { q: "Are you sure you want to permanently erase the items in the Trash?", button: "Empty Trash",
                         info: "You can\u2019t undo this action.", icon: "finder", noTimer: true }
    })
    readonly property var text: copy[action] || copy.restart

    Component.onCompleted: {
        LayerShell.configure(dlg, "shelf-session", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => dlg.action !== "")
    }
    onActionChanged: if (action !== "") { remaining = 60; keys.forceActiveFocus(); Qt.callLater(syncBlur) }
    function syncBlur() { LayerShell.setBlurRect(dlg, card.x, card.y, card.width, card.height) }

    Timer {
        running: dlg.visible && !dlg.text.noTimer
        interval: 1000; repeat: true
        onTriggered: if (--dlg.remaining <= 0) ShellState.commitSession()
    }
    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.18) }   // light dim behind the alert
    MouseArea { anchors.fill: parent }                                    // modal

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: ShellState.cancelSession()
        Keys.onReturnPressed: ShellState.commitSession()
        Keys.onEnterPressed: ShellState.commitSession()
    }

    Item {
        id: card
        width: 260
        height: col.implicitHeight + 32
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.08
        onWidthChanged: dlg.syncBlur()
        onHeightChanged: dlg.syncBlur()
        Rectangle {
            anchors.fill: parent
            radius: Tokens.windowRadius + 9   // alerts are rounder than windows
            color: Qt.rgba(Tokens.glassTint.r, Tokens.glassTint.g, Tokens.glassTint.b, Math.min(0.92, Tokens.glassTint.a + 0.25))
            border.width: 1
            border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.08)
        }
        Column {
            id: col
            x: 16; y: 18
            width: parent.width - 32
            spacing: 10
            AppIcon { name: dlg.text.icon || "system-settings"; size: 56; anchors.horizontalCenter: parent.horizontalCenter }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: dlg.text.q
                font: Tokens.headlineStyleFont   // HIG headline = Bold (alert titles)
                color: Tokens.labelPrimary
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: dlg.text.info ? dlg.text.info
                      : ("If you do nothing, the computer will " + dlg.text.verb + " automatically in " + dlg.remaining + " seconds.")
                        .replace("the computer will log you out", "you will be logged out")
                font: Tokens.footnoteStyleFont
                color: Tokens.labelSecondary
            }
            Item { width: 1; height: 4 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                Repeater {
                    model: [ { label: "Cancel", primary: false }, { label: dlg.text.button, primary: true } ]
                    delegate: Rectangle {
                        required property var modelData
                        width: (col.width - 8) / 2; height: 28
                        radius: height / 2
                        color: modelData.primary ? Tokens.accent
                             : (Tokens.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.07))
                        opacity: tap.pressed ? 0.75 : 1
                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            font: Tokens.bodyFont
                            color: modelData.primary ? "white" : Tokens.labelPrimary
                        }
                        TapHandler { id: tap; onTapped: modelData.primary ? ShellState.commitSession() : ShellState.cancelSession() }
                    }
                }
            }
        }
    }
}
