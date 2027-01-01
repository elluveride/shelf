import QtQuick
import ShelfKit
import ShelfPhone

// No phone yet: the QR code for two minutes, or six digits to compare when the phone has no camera at hand
Column {
    id: page
    spacing: Tokens.phoneAppGap
    topPadding: 4
    readonly property var p: Phone.pairing
    readonly property bool open: p.link !== undefined
    readonly property bool comparing: open && !!p.code
    Component.onCompleted: if (!open) Phone.startPairing()

    Hero {
        title: page.comparing ? qsTr("Is This Your Phone?") : qsTr("Connect Your Phone")
        text: Phone.denied ? qsTr("The phone service doesn't recognise this window as part of Shelf, so it shows no code. This can happen after an update: close Phone and open it again. If that doesn't help, log out and in again.")
              : Phone.state.trouble === "network" ? qsTr("This computer isn't in a home network right now. Connect it to the same Wi-Fi or router as your phone.")
              : Phone.state.trouble === "port" ? qsTr("Another program uses port 47321, so your phone can't get through.")
              : page.comparing ? qsTr("“%1” wants to connect. It must show the same number.").arg(page.p.candidate || "")
              : qsTr("Open the app Shelf on your phone and scan this code.")
    }

    FirewallNote { visible: Phone.firewallCommand !== "" && !Phone.denied && !page.comparing && !Phone.state.trouble }

    Rectangle {
        visible: page.open && !page.comparing && !Phone.state.trouble
        anchors.horizontalCenter: parent.horizontalCenter
        width: Tokens.phoneAppQrSize + 2 * Tokens.phoneAppQrPadding; height: width
        radius: Tokens.phoneAppQrRadius
        color: Tokens.phoneAppQrPaper
        border { width: Tokens.dark ? 0 : 1; color: Tokens.separator }
        Image {
            objectName: "qrCode"
            anchors.centerIn: parent
            width: Tokens.phoneAppQrSize; height: width
            source: page.open ? "image://qr/" + encodeURIComponent(page.p.link) : ""
            sourceSize: Qt.size(2 * width, 2 * height)
            smooth: false; cache: false
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("QR code for connecting your phone")
        }
    }
    Text {
        visible: page.open && !page.comparing && !Phone.state.trouble
        width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        Accessible.role: Accessible.StaticText; Accessible.name: text
        text: qsTr("The code works for %1 more seconds, and only once. No camera at hand? Choose “Compare six digits instead” on the phone.").arg(page.p.seconds || 0)
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
    }

    // ---- six digits
    Text {
        objectName: "pairCode"
        visible: page.comparing
        width: parent.width; horizontalAlignment: Text.AlignHCenter
        text: (page.p.code || "").slice(0, 3) + " " + (page.p.code || "").slice(3)
        font { family: Tokens.fontFamilyMono; pixelSize: Tokens.phoneAppCodeSize; letterSpacing: Tokens.phoneAppCodeSpacing }
        color: Tokens.labelPrimary
        Accessible.role: Accessible.StaticText
        Accessible.name: (page.p.code || "").split("").join(" ")
    }
    Row {
        id: answer
        visible: page.comparing
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Tokens.phoneAppGap
        // another phone's number may come up under the pointer: Pair waits a moment for each
        property bool armed: false
        readonly property string code: page.p.code || ""
        onCodeChanged: { armed = false; arming.restart() }
        Timer { id: arming; interval: Tokens.phoneAppCodeArmMs; running: true; onTriggered: answer.armed = true }
        PushButton {
            objectName: "codeNo"; capsule: true
            text: qsTr("Not My Phone")
            Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
            onClicked: Phone.answerCode(answer.code, false)
        }
        PushButton {
            objectName: "codeYes"; capsule: true; primary: true
            enabled: answer.armed && !page.p.accepted
            text: page.p.accepted ? qsTr("Waiting for the Phone…") : qsTr("The Same Number")
            Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
            onClicked: Phone.answerCode(answer.code, true)
        }
    }

    PushButton {
        objectName: "newCode"
        visible: !page.open && !Phone.denied
        anchors.horizontalCenter: parent.horizontalCenter
        primary: true; capsule: true
        text: qsTr("Show a New Code")
        Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: clicked()
        onClicked: Phone.startPairing()
    }
    Item { width: 1; height: Tokens.phoneAppGap }
    PowerRow {}
}
