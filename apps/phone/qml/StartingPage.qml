import QtQuick
import ShelfKit
import ShelfPhone

Column {
    spacing: Tokens.phoneAppMargin
    topPadding: Tokens.phoneAppMargin
    Hero {
        title: Phone.failed ? qsTr("Phone Didn't Start") : qsTr("Starting…")
        text: Phone.failed ? qsTr("Turn it off and on again. If that doesn't help, the service shelf-phone says why in the log.") : ""
    }
    PushButton {
        visible: Phone.failed
        anchors.horizontalCenter: parent.horizontalCenter
        capsule: true
        text: qsTr("Turn Off")
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: clicked()
        onClicked: Phone.turn(false)
    }
}
