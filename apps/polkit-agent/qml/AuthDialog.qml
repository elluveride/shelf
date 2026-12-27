import QtQuick
import QtQuick.Window
import ShelfKit

// Golden Gate authentication alert (macOS: "<App> wants to make changes. Enter your password to allow this." with
// User Name / Password fields and Cancel / OK; the card style is the permission alert's, ref
// 27-Golden-Gate-Finder-Accessory-Permission.png, no auth-dialog ref in the pack). Wrong password: the card shakes
// and the field clears. `request` is AuthRequest (src/agent.h).
Window {
    id: dlg
    required property var request
    flags: Qt.Dialog | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: "Authentication"
    width: Tokens.portalDialogWidth
    height: card.implicitHeight
    x: (Screen.width - width) / 2
    y: (Screen.height - height) / 3

    Connections {
        target: dlg.request
        function onFailed() { password.text = ""; password.focusInput(); shake.restart() }
        function onFinished() { dlg.close() }
    }
    onClosing: dlg.request.cancel()
    Shortcut { sequences: ["Escape", "Ctrl+."]; onActivated: dlg.request.cancel() }
    function submit() { if (password.text !== "" && !dlg.request.busy) dlg.request.submit(password.text) }

    Rectangle {
        id: card
        width: Tokens.portalDialogWidth
        height: parent.height
        implicitHeight: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        // the content swings (a Wayland client can't move its own window, and a wider transparent window would
        // carry the shadow around an empty margin)
        SequentialAnimation {
            id: shake
            MotionAnimation { target: swing; property: "x"; to: -Tokens.portalDialogShakeAmplitude; role: "shake"; curve: "easeOut" }
            MotionAnimation { target: swing; property: "x"; to: Tokens.portalDialogShakeAmplitude; role: "shake"; curve: "easeInOut" }
            MotionAnimation { target: swing; property: "x"; to: -Tokens.portalDialogShakeAmplitude / 2; role: "shake"; curve: "easeInOut" }
            MotionAnimation { target: swing; property: "x"; to: 0; role: "shake"; curve: "easeIn" }
        }
        WindowDragArea { window: dlg; anchors.fill: parent }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: Tokens.windowOutlineInnerHighlight
            border.color: Tokens.windowHighlight
        }
        Column {
            id: col
            x: Tokens.portalDialogPadding
            y: Tokens.portalDialogIconTop
            transform: Translate { id: swing }
            width: parent.width - 2 * Tokens.portalDialogPadding
            spacing: 0
            readonly property real inset: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            Item {
                width: parent.width; height: Tokens.portalDialogIconSize
                AppIcon {   // the lock badge sits on the asking app's icon, like macOS
                    id: icon
                    x: col.inset
                    name: "system-settings"
                    size: Tokens.portalDialogIconSize
                }
                Rectangle {
                    x: icon.x + icon.width - width * 0.8; y: icon.height - height * 0.9
                    width: Tokens.portalDialogIconSize * 0.46; height: width; radius: width / 2
                    color: Tokens.portalDialogBackground
                    SFSymbol { anchors.centerIn: parent; name: "lock.fill"; pointSize: parent.width * 0.5; color: Tokens.labelPrimary }
                }
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.appName !== "" ? dlg.request.appName + " wants to make changes." : "Shelf wants to make changes."
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap }
            Text {
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.message + (dlg.request.message.endsWith(".") ? "" : ".") + " Enter your password to allow this."
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            // user: a pop-up when polkit offers several identities (admin users, root)
            PanelField {
                visible: dlg.request.identities.length <= 1
                width: parent.width
                text: dlg.request.identities.length > 0 ? dlg.request.identities[0].name : ""
                readOnly: true
            }
            Item {
                visible: dlg.request.identities.length > 1
                width: parent.width; height: Tokens.filePanelFieldHeight
                Rectangle {
                    id: userBox
                    anchors.fill: parent
                    radius: Tokens.filePanelFieldRadius
                    color: userTap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton
                    Text {
                        x: 8; anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 30
                        text: dlg.request.identities.length > 0 ? dlg.request.identities[dlg.request.identity].name : ""
                        font: Tokens.bodyFont; color: Tokens.labelPrimary; elide: Text.ElideRight
                    }
                    SFSymbol {
                        anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                        name: "chevron.up.chevron.down"; pointSize: 9; color: Tokens.labelPrimary
                    }
                    TapHandler { id: userTap; onTapped: dlg.request.identity = (dlg.request.identity + 1) % dlg.request.identities.length }
                }
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap }
            PanelField {
                id: password
                width: parent.width
                placeholder: dlg.request.prompt.replace(/[:\s]+$/, "") || "Password"
                secret: true
                focus: true
                enabled: !dlg.request.busy
                onAccepted: dlg.submit()
                Component.onCompleted: focusInput()
            }
            Text {
                visible: dlg.request.error !== ""
                topPadding: Tokens.portalDialogBodyGap
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.error
                font: Tokens.captionFont
                color: Tokens.labelSecondary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: [["Cancel", false], ["OK", true]]
                    Rectangle {
                        required property var modelData
                        readonly property bool lit: modelData[1] && password.text !== "" && !dlg.request.busy && Window.active
                        width: (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
                                   : (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                        Text {
                            anchors.centerIn: parent
                            text: parent.modelData[0]
                            font: Tokens.bodyFont
                            color: parent.lit ? "white" : parent.modelData[1] ? Tokens.filePanelControlTextDisabled : Tokens.labelPrimary
                        }
                        TapHandler { id: tap; onTapped: parent.modelData[1] ? dlg.submit() : dlg.request.cancel() }
                    }
                }
            }
        }
    }
}
