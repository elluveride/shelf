import QtQuick
import ShelfKit

// Below the music services, while the chosen one's app is missing: what will be installed and from whom, then its progress.
// `setup` is the module's MusicSetup.
Group {
    id: box
    required property var setup
    readonly property real pad: Tokens.settingsGroupPadding
    visible: setup.wanted !== ""
    Item {
        width: parent.width
        height: col.height + 2 * box.pad
        Column {
            id: col
            x: box.pad; y: box.pad
            width: parent.width - 2 * box.pad
            spacing: Tokens.settingsDetailGap + 4
            Text { width: parent.width; text: box.setup.app.title || ""; font: Tokens.bodyFont; color: Tokens.labelPrimary; wrapMode: Text.WordWrap }
            Text {
                objectName: "musicAppAbout"
                width: parent.width
                text: box.setup.error !== "" ? box.setup.error : box.setup.app.about || ""
                textFormat: Text.PlainText
                font: Tokens.subheadlineStyleFont
                color: box.setup.error !== "" ? Tokens.trafficClose : Tokens.labelSecondary
                wrapMode: Text.Wrap
                maximumLineCount: 5; elide: Text.ElideRight
            }
            Item {
                width: parent.width
                height: Tokens.settingsButtonHeight
                Rectangle {
                    objectName: "musicProgress"
                    visible: box.setup.busy
                    anchors { left: parent.left; right: buttons.left; rightMargin: Tokens.settingsTrailGap; verticalCenter: parent.verticalCenter }
                    height: 4; radius: 2
                    color: Tokens.settingsControl
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: qsTr("Installing %1").arg(box.setup.app.name || "")
                    Rectangle { width: Math.max(parent.height, parent.width * box.setup.progress); height: parent.height; radius: 2; color: Tokens.accent }
                }
                Row {
                    id: buttons
                    anchors.right: parent.right
                    spacing: Tokens.settingsTrailSpacing
                    PushButton {
                        objectName: "musicCancel"
                        text: qsTr("Cancel"); onClicked: box.setup.cancel()
                        Accessible.role: Accessible.Button; Accessible.name: text
                    }
                    PushButton {
                        objectName: "musicInstall"
                        visible: !box.setup.busy
                        primary: true
                        text: box.setup.error !== "" ? qsTr("Try Again") : qsTr("Install %1").arg(box.setup.app.name || "")
                        onClicked: box.setup.install()
                        Accessible.role: Accessible.Button; Accessible.name: text
                    }
                }
            }
        }
    }
}
