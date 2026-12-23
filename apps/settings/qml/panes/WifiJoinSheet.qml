import QtQuick
import ShelfKit
import ShelfSettings

// Settings > Wi-Fi: "The Wi-Fi network “X” requires a WPA2 password." 802.1X networks ask for a user name too, and
// optionally the server name its certificate must carry. A refused password brings the sheet back with a red line.
AlertSheet {
    id: sheet
    property string ssid
    property string security
    property bool enterprise: false
    readonly property bool joining: Wifi.joiningSsid !== "" && Wifi.joiningSsid === ssid
    property string dismissed   // cancelled while NetworkManager was still trying
    symbol: "wifi"
    title: enterprise ? qsTr("The Wi-Fi network \u201c%1\u201d requires a user name and password.").arg(ssid)
                      : qsTr("The Wi-Fi network \u201c%1\u201d requires a %2 password.").arg(ssid).arg(security || "WPA2")
    message: enterprise ? qsTr("Without a server name, Shelf can\u2019t check that this network is genuine. Ask the network\u2019s administrator for it, or join only if you trust the network.") : ""
    acceptText: joining ? qsTr("Joining\u2026") : qsTr("Join")
    acceptEnabled: !joining && password.text !== "" && (!enterprise || user.text !== "")
    onAccepted: Wifi.join(ssid, password.text, enterprise ? user.text.trim() : "", enterprise ? domain.text.trim() : "")
    onCanceled: { dismissed = joining ? ssid : ""; open = false; Wifi.clearError() }
    onCancelClicked: canceled()

    function ask(name, sec, eap) {
        if (name !== ssid || !open) {   // a refused password keeps what was typed
            password.text = user.text = domain.text = ""
            show.checked = false
        }
        dismissed = ""
        ssid = name; security = sec; enterprise = eap
        open = true
        if (enterprise && user.text === "") user.focusInput()
        else password.focusInput()
    }
    onOpenChanged: if (!open) password.text = ""   // never kept around

    SheetField {
        id: user
        inputName: "wifiUser"
        visible: sheet.enterprise
        enabled: !sheet.joining
        label: qsTr("User name:")
        onAccepted: password.focusInput()
    }
    SheetField {
        id: password
        inputName: "wifiPassword"
        enabled: !sheet.joining
        label: qsTr("Password:")
        secret: true
        reveal: show.checked
        onAccepted: sheet.accept()
    }
    SheetField {
        id: domain
        inputName: "wifiDomain"
        visible: sheet.enterprise
        enabled: !sheet.joining
        label: qsTr("Server name:")
        placeholder: qsTr("Optional, e.g. wifi.school.edu")
        onAccepted: sheet.accept()
    }
    Item {
        width: parent.width; height: Tokens.settingsCheckbox
        Row {
            objectName: "wifiShowPassword"
            x: Tokens.settingsWifiLabelWidth + Tokens.settingsWifiLabelGap
            spacing: Tokens.settingsWifiTextGap
            CheckBox { id: show; onToggled: (v) => checked = v }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Show password"); font: Tokens.bodyFont; color: Tokens.labelPrimary
                TapHandler { onTapped: show.checked = !show.checked }
            }
        }
    }
    Text {
        objectName: "wifiSheetError"
        visible: Wifi.error !== "" && Wifi.errorSsid === sheet.ssid
        x: Tokens.settingsWifiLabelWidth + Tokens.settingsWifiLabelGap
        width: parent.width - x
        text: Wifi.error; font: Tokens.subheadlineStyleFont; color: Tokens.portalDialogError; wrapMode: Text.Wrap
    }
}
