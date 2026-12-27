import QtQuick
import QtQuick.Dialogs
import QtQuick.Effects
import ShelfKit
import ShelfSetup

// Account picture: saved to ~/.face.icon (the login screen) and ~/.face. Pictures come from the asset pack's
// user-pictures (shelf-assets import) or Plasma's avatars; any image file works too.
SetupPage {
    id: page
    symbol: "person.crop.circle.fill"
    title: qsTr("Choose Your Picture")
    subtitle: qsTr("This picture appears on the login screen, the lock screen and in System Settings.")
    readonly property var pictures: SetupAssistant.userPictures()
    property url chosen: ""
    property int revision: 0
    Connections {
        target: SetupAssistant
        function onPictureChanged() { page.revision += 1 }
    }

    component Round: Item {
        id: round
        property url source
        Image {
            id: img
            anchors.fill: parent
            source: round.source
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
            visible: false
        }
        Rectangle { id: m; anchors.fill: parent; radius: width / 2; visible: false; layer.enabled: true }
        MultiEffect { anchors.fill: parent; source: img; maskEnabled: true; maskSource: m; visible: img.status === Image.Ready }
        Rectangle { anchors.fill: parent; radius: width / 2; color: "transparent"; border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.1) }
    }

    Row {
        width: parent.width
        height: parent.height
        spacing: 28
        Column {
            id: hero
            width: Tokens.setupAssistantPictureHero + 40
            spacing: 10
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Tokens.setupAssistantPictureHero; height: width
                Rectangle {   // placeholder when nothing is set yet
                    anchors.fill: parent; radius: width / 2
                    color: Tokens.settingsControl
                    visible: SetupAssistant.userPicture.toString() === ""
                    SFSymbol { anchors.centerIn: parent; name: "person.crop.circle.fill"; pointSize: parent.width / 1.6; color: Tokens.labelTertiary }
                }
                Round {   // same file name after every change: the query makes Image load it again
                    anchors.fill: parent
                    visible: SetupAssistant.userPicture.toString() !== ""
                    source: visible ? SetupAssistant.userPicture + "?r=" + page.revision : ""
                }
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: SetupAssistant.userName
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
            }
            SetupButton {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Choose File…")
                onClicked: dialog.open()
            }
        }
        Item {
            width: parent.width - hero.width - parent.spacing
            height: parent.height
            Text {
                visible: page.pictures.length === 0
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("No account pictures are installed. Choose any picture with Choose File…, or import the macOS user pictures with shelf-assets.")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
            Flickable {
                id: scrolled
                Scroller { of: scrolled }
                anchors.fill: parent
                contentHeight: flow.height + 8
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                Flow {
                    id: flow
                    x: 4; y: 4
                    width: parent.width - 8
                    spacing: Tokens.setupAssistantPictureGap
                    Repeater {
                        model: page.pictures
                        Item {
                            id: pic
                            required property var modelData
                            objectName: "picture-" + modelData.name
                            width: Tokens.setupAssistantPictureSize; height: width
                            Rectangle {
                                visible: page.chosen.toString() === pic.modelData.url.toString()
                                anchors.fill: parent; anchors.margins: -4
                                radius: width / 2; color: "transparent"
                                border.width: 3; border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
                            }
                            Round { anchors.fill: parent; source: pic.modelData.url }
                            TapHandler {
                                onTapped: if (SetupAssistant.setUserPicture(pic.modelData.url)) page.chosen = pic.modelData.url
                            }
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: dialog
        title: qsTr("Choose a Picture")
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.tif *.tiff *.bmp)")]
        onAccepted: if (SetupAssistant.setUserPicture(selectedFile)) page.chosen = ""
    }
}
