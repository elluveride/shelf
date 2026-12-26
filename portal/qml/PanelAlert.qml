import QtQuick
import ShelfKit

// In-panel alert (Save: "“x” already exists. Do you want to replace it?"): dims the panel and shows a centred card
// with the app's question, detail text and Cancel / Replace, like a macOS alert sheet on the panel. Cancel is the default:
// the Return that chose the name, held a moment too long, must not replace a file as well.
Item {
    id: alert
    property string message
    property string info
    property string okText: "OK"
    property string cancelText: "Cancel"
    property var action: null
    visible: false
    anchors.fill: parent
    z: 100
    property Item before: null   // had the keyboard: gets it back, to type another name
    function show(m, i, ok, act) {
        before = Window.activeFocusItem
        message = m; info = i; okText = ok; action = act
        visible = true
        cancelButton.forceActiveFocus()
    }
    function dismiss() {
        visible = false
        if (before) before.forceActiveFocus()
    }
    function confirm() {
        visible = false
        if (action) action()
    }
    Keys.onEscapePressed: dismiss()
    Keys.onReturnPressed: dismiss()
    Keys.onEnterPressed: dismiss()

    Rectangle {
        anchors.fill: parent
        radius: Tokens.filePanelRadius
        color: Tokens.filePanelShade
        TapHandler {}   // swallow clicks on the dimmed panel
    }
    Rectangle {
        anchors.centerIn: parent
        width: Tokens.filePanelAlertWidth
        height: col.implicitHeight + 2 * Tokens.filePanelAlertPadding
        radius: Tokens.filePanelRadius
        color: Tokens.finderPanel
        border.width: 1
        border.color: Tokens.filePanelStroke
        Column {
            id: col
            x: Tokens.filePanelAlertPadding; y: Tokens.filePanelAlertPadding
            width: parent.width - 2 * Tokens.filePanelAlertPadding
            spacing: 10
            AppIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "finder"; size: Tokens.filePanelAlertIcon }
            Text {
                width: parent.width
                text: alert.message
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }
            Text {
                visible: text !== ""
                width: parent.width
                text: alert.info
                font: Tokens.captionFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Tokens.filePanelButtonGap
                PanelButton {
                    id: cancelButton
                    width: (col.width - Tokens.filePanelButtonGap) / 2
                    text: alert.cancelText
                    isDefault: true
                    onClicked: alert.dismiss()
                }
                PanelButton {
                    id: okButton
                    width: (col.width - Tokens.filePanelButtonGap) / 2
                    text: alert.okText
                    destructive: true
                    onClicked: alert.confirm()
                }
            }
        }
    }
}
