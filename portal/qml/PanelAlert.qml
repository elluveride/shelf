import QtQuick
import ShelfKit

// In-panel alert (Save: "“x” already exists. Do you want to replace it?"): dims the panel and shows a centred card
// with the app's question, detail text and Cancel / default buttons, like a macOS alert sheet on the panel.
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
    function show(m, i, ok, act) {
        message = m; info = i; okText = ok; action = act
        visible = true
        okButton.forceActiveFocus()
    }
    function dismiss() { visible = false }
    function confirm() {
        visible = false
        if (action) action()
    }
    Keys.onEscapePressed: dismiss()
    Keys.onReturnPressed: confirm()
    Keys.onEnterPressed: confirm()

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
                    width: (col.width - Tokens.filePanelButtonGap) / 2
                    text: alert.cancelText
                    onClicked: alert.dismiss()
                }
                PanelButton {
                    id: okButton
                    width: (col.width - Tokens.filePanelButtonGap) / 2
                    text: alert.okText
                    isDefault: true
                    onClicked: alert.confirm()
                }
            }
        }
    }
}
