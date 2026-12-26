import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Restart / Shut Down / Log Out confirmation (macOS): the Golden Gate alert (portalDialog tokens, measured on
// 27-Golden-Gate-Finder-Accessory-Permission.png: icon top-left, bold title and body left-aligned, two capsules,
// default on the right), the "Reopen windows when logging back in" check box, and the action runs by itself
// after 60 s. Esc or Cancel aborts; ksmserver then asks apps to close. Also reached through org.kde.LogoutPrompt
// (power button, Ctrl+Alt+Del: ShellState owns the name, so KDE's ksmserver-logout-greeter never shows), and
// for the Dock's Empty Trash, and for Sleep if the computer never came back from the last one (no timer, no check box).
Window {
    id: dlg
    property bool live: true   // OnDemand: complete and allowed to open
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-session"
    visible: false
    readonly property string action: live ? ShellState.confirmSession : ""
    property int remaining: 60
    readonly property var copy: ({
        restart: { q: "Are you sure you want to restart your computer now?", verb: "restart", button: "Restart" },
        shutdown: { q: "Are you sure you want to shut down your computer now?", verb: "shut down", button: "Shut Down" },
        logout: { q: "Are you sure you want to quit all applications and log out now?", verb: "log you out", button: "Log Out" },
        sleep: { q: "Are you sure you want to put your computer to sleep?", button: "Sleep", info: ShellState.sleepWarning, noTimer: true },
        "empty-trash": { q: "Are you sure you want to permanently erase the items in the Trash?", button: "Empty Trash",
                         info: "You can\u2019t undo this action.", icon: "finder", noTimer: true, erases: true }
    })
    readonly property var text: copy[action] || copy.restart
    readonly property bool session: !text.noTimer
    readonly property bool erases: !!text.erases   // then Return is Cancel
    function pressDefault() { if (erases) ShellState.cancelSession(); else ShellState.commitSession() }

    Component.onCompleted: {
        LayerShell.configure(dlg, "shelf-session", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => dlg.action !== "")
    }
    onActionChanged: if (action !== "") { remaining = 60; keys.forceActiveFocus(); Qt.callLater(syncBlur) }
    // the card is an opaque alert fill (portalDialogBackground): no glass behind it (a rectangular blur rect showed
    // square corners around the rounded card); 1 x 1 in the corner as the hidden Dock does, so the shade isn't blurred
    function syncBlur() { LayerShell.setBlurRect(dlg, 0, 0, 1, 1) }

    Timer {
        running: dlg.visible && dlg.session
        interval: 1000; repeat: true
        onTriggered: if (--dlg.remaining <= 0) ShellState.commitSession()
    }
    Rectangle { anchors.fill: parent; color: Tokens.portalDialogDim }   // light shade behind the alert
    MouseArea { anchors.fill: parent }                                    // modal

    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: ShellState.cancelSession()
        Keys.onReturnPressed: dlg.pressDefault()
        Keys.onEnterPressed: dlg.pressDefault()
        Keys.onSpacePressed: if (dlg.session) ShellState.reopenWindows = !ShellState.reopenWindows
    }

    Rectangle {
        id: card
        objectName: "sessionAlert"
        width: Tokens.portalDialogWidth
        height: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.08
        onWidthChanged: dlg.syncBlur()
        onHeightChanged: dlg.syncBlur()
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        Rectangle {   // window rim
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: Tokens.windowOutlineInnerHighlight
            border.color: Tokens.windowHighlight
        }
        Column {
            id: col
            readonly property real inset: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            x: Tokens.portalDialogPadding
            y: Tokens.portalDialogIconTop
            width: parent.width - 2 * Tokens.portalDialogPadding
            spacing: 0
            AppIcon { x: col.inset; name: dlg.text.icon || "system-settings"; size: Tokens.portalDialogIconSize }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                x: col.inset
                width: col.width - 2 * col.inset
                wrapMode: Text.Wrap
                text: dlg.text.q
                font: Tokens.headlineStyleFont   // HIG headline = Bold (alert titles)
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap }
            Text {
                objectName: "sessionCountdown"
                x: col.inset
                width: col.width - 2 * col.inset
                wrapMode: Text.Wrap
                text: dlg.text.info ? dlg.text.info
                      : (dlg.text.verb === "log you out"
                         ? "If you do nothing, you will be logged out automatically in " + dlg.remaining + " seconds."
                         : "If you do nothing, the computer will " + dlg.text.verb + " automatically in " + dlg.remaining + " seconds.")
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap; visible: dlg.session }
            Item {   // macOS check box: rounded square, accent-filled with a white check when on
                id: reopen
                objectName: "reopenWindows"
                visible: dlg.session
                x: col.inset
                width: col.width - 2 * col.inset
                height: Math.max(box.height, label.implicitHeight)
                Rectangle {
                    id: box
                    y: (label.lineCount > 1 ? 0 : (parent.height - height) / 2) + 1
                    width: Tokens.settingsCheckBox; height: width
                    radius: Tokens.settingsCheckBoxRadius
                    color: ShellState.reopenWindows ? Tokens.accent : Tokens.portalDialogButton
                    border.width: ShellState.reopenWindows ? 0 : 1
                    border.color: Tokens.portalDialogStroke
                    SFSymbol {
                        visible: ShellState.reopenWindows
                        anchors.centerIn: parent
                        name: "checkmark"; pointSize: Tokens.settingsCheckBox * 0.65
                        color: "white"
                    }
                }
                Text {
                    id: label
                    x: box.width + Tokens.portalDialogBodyGap
                    width: parent.width - x
                    wrapMode: Text.Wrap
                    text: "Reopen windows when logging back in"
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                }
                TapHandler { onTapped: ShellState.reopenWindows = !ShellState.reopenWindows }
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: [ { label: "Cancel", primary: false }, { label: dlg.text.button, primary: true } ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool lit: modelData.primary !== dlg.erases
                        width: (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
                                                 : (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            font: Tokens.bodyFont
                            color: parent.lit ? "white" : modelData.primary ? Tokens.portalDialogError : Tokens.labelPrimary
                        }
                        TapHandler { id: tap; onTapped: modelData.primary ? ShellState.commitSession() : ShellState.cancelSession() }
                    }
                }
            }
        }
    }
}
