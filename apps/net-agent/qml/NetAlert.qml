import QtQuick
import QtQuick.Window
import ShelfKit

// Golden Gate alert for shelf-net-agent (portalDialog card like the polkit alert): Wi-Fi / 802.1X / VPN secrets
// for NetworkManager ("The Wi-Fi network “X” requires a WPA2 password." Password, Show password, Cancel / Join),
// Bluetooth pairing for BlueZ ("Is this code shown on “X”?" 123456, Cancel / Pair) and KIO server logins ("Enter
// your name and password for the server “X”." Name, Password, Remember this password in my keychain, Cancel /
// Connect). `request` is NetRequest (src/netrequest.h); nothing is sent before a button is pressed.
Window {
    id: dlg
    required property var request
    flags: Qt.Dialog | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: request.kind === "server" ? "Connect to Server" : request.kind.startsWith("bt") ? "Bluetooth" : "Network"
    width: Tokens.portalDialogWidth
    height: card.implicitHeight
    x: (Screen.width - width) / 2
    y: (Screen.height - height) / 3

    readonly property bool canAccept: dlg.request.acceptLabel !== ""
                                      && (!dlg.request.askPassword || password.text !== "")
                                      && (!dlg.request.askUser || dlg.request.userReadOnly || user.text !== "")
    function submit() {
        if (!canAccept) return
        dlg.request.accept(user.text, password.text, check.checked)
    }
    Connections {
        target: dlg.request
        function onClosed() { dlg.close() }
    }
    onClosing: dlg.request.reject()
    Shortcut { sequences: ["Escape", "Ctrl+."]; onActivated: dlg.request.reject() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: dlg.request.acceptLabel !== "" && !dlg.request.askPassword && !dlg.request.askUser; onActivated: dlg.submit() }
    Component.onCompleted: {
        if (dlg.request.askUser && !dlg.request.userReadOnly && user.text === "") user.focusInput()
        else if (dlg.request.askPassword) password.focusInput()
    }

    Rectangle {
        id: card
        width: Tokens.portalDialogWidth
        height: parent.height
        implicitHeight: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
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
            width: parent.width - 2 * Tokens.portalDialogPadding
            spacing: 0
            readonly property real inset: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            Rectangle {   // the module's glyph on an accent tile (Wi-Fi / Bluetooth / network server)
                objectName: "netAlertIcon"
                x: col.inset
                width: Tokens.portalDialogIconSize; height: width
                radius: Tokens.netAlertIconRadius
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.lighter(Tokens.accent, 1.18) }
                    GradientStop { position: 1; color: Tokens.accent }
                }
                SFSymbol { anchors.centerIn: parent; name: dlg.request.symbol; pointSize: Tokens.netAlertIconGlyph; color: "white" }
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                objectName: "netAlertTitle"
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.title
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: dlg.request.message !== "" ? Tokens.portalDialogBodyGap : 0 }
            Text {
                visible: dlg.request.message !== ""
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.message
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: dlg.request.code !== "" ? Tokens.netAlertCodeTop : 0 }
            Text {   // the pairing code to compare / type
                objectName: "netAlertCode"
                visible: dlg.request.code !== ""
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: dlg.request.code
                font.family: Tokens.largeTitleStyleEmphasizedFont.family
                font.pixelSize: Tokens.largeTitleStyleEmphasizedFont.pixelSize
                font.weight: Tokens.largeTitleStyleEmphasizedFont.weight
                font.letterSpacing: Tokens.netAlertCodeTracking
                font.features: { "tnum": 1 }
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: dlg.request.code !== "" ? Tokens.netAlertCodeBottom : 0 }
            Item { width: 1; height: dlg.request.askUser || dlg.request.askPassword ? Tokens.portalDialogTitleGap : 0 }
            AlertField {
                id: user
                visible: dlg.request.askUser
                inputName: "netAlertUser"
                width: parent.width
                text: dlg.request.user
                placeholder: qsTr("Name")
                readOnly: dlg.request.userReadOnly
                onAccepted: password.focusInput()
            }
            Item { width: 1; height: dlg.request.askUser && dlg.request.askPassword ? Tokens.netAlertFieldGap : 0 }
            AlertField {
                id: password
                visible: dlg.request.askPassword
                inputName: "netAlertPassword"
                width: parent.width
                placeholder: dlg.request.passwordLabel
                secret: !dlg.request.numeric
                reveal: show.checked
                numeric: dlg.request.numeric
                onAccepted: dlg.submit()
            }
            Item { width: 1; height: show.visible || check.visible ? Tokens.netAlertCheckTop : 0 }
            CheckRow {
                id: show
                objectName: "netAlertShowPassword"
                visible: dlg.request.showPasswordToggle
                x: col.inset; width: parent.width - 2 * x
                text: qsTr("Show password")
            }
            Item { width: 1; height: show.visible && check.visible ? Tokens.netAlertCheckTop : 0 }
            CheckRow {
                id: check
                objectName: "netAlertRemember"
                visible: dlg.request.checkLabel !== ""
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.checkLabel
                checked: dlg.request.checkDefault
            }
            Text {
                objectName: "netAlertError"
                visible: dlg.request.error !== ""
                topPadding: Tokens.portalDialogBodyGap
                x: col.inset; width: parent.width - 2 * x
                text: dlg.request.error
                font: Tokens.captionFont
                color: Tokens.portalDialogError
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    // [label, default]: one capsule (Cancel) when there's nothing to answer (a code to type)
                    model: dlg.request.acceptLabel !== "" ? [[dlg.request.rejectLabel, false], [dlg.request.acceptLabel, true]]
                                                          : [[dlg.request.rejectLabel, false]]
                    Rectangle {
                        required property var modelData
                        required property int index
                        objectName: modelData[1] ? "netAlertAccept" : "netAlertReject"
                        readonly property bool lit: modelData[1] && dlg.canAccept && Window.active
                        width: dlg.request.acceptLabel !== "" ? (col.width - Tokens.portalDialogButtonGap) / 2 : col.width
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
                        TapHandler { id: tap; onTapped: parent.modelData[1] ? dlg.submit() : dlg.request.reject() }
                    }
                }
            }
        }
    }
}
