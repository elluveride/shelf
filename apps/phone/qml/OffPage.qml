import QtQuick
import ShelfKit
import ShelfPhone

Column {
    spacing: Tokens.phoneAppMargin
    topPadding: Tokens.phoneAppMargin
    Hero {
        title: qsTr("Use Your Phone on This Computer")
        text: qsTr("See its notifications, answer texts, and send files and pages both ways. Everything stays in your home network: no account, no server.")
    }
    PushButton {
        objectName: "turnOn"
        anchors.horizontalCenter: parent.horizontalCenter
        primary: true; capsule: true
        text: qsTr("Turn On Phone")
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: clicked()
        onClicked: Phone.turn(true)
    }
    Text {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        text: qsTr("While Phone is on, this computer listens for your phone on port 47321 of your home network. It answers only the one you connect.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary
    }
}
