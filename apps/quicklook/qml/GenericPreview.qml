import QtQuick
import QtQuick.Window
import ShelfKit

// Everything else (and folders, and media without QtMultimedia): the big file icon with name, kind/size and
// modification date beside it, like macOS.
Item {
    id: root
    property var window
    Row {
        anchors.centerIn: parent
        spacing: Tokens.quicklookGenericGap
        Image {
            id: icon
            width: Tokens.quicklookGenericIcon
            height: width
            anchors.verticalCenter: parent.verticalCenter
            source: "image://qlicon/" + (quickLook.iconName || "unknown")
            sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
            smooth: true
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            width: Math.min(implicitWidth, root.width - icon.width - Tokens.quicklookGenericGap - 2 * Tokens.quicklookTextPadding)
            Text {
                width: parent.width
                text: quickLook.fileName
                elide: Text.ElideMiddle
                font.family: Tokens.fontFamilyText
                font.pixelSize: Tokens.quicklookGenericNameSize
                font.weight: Font.Bold
                color: Tokens.quicklookTitle
            }
            Text {
                text: quickLook.detailText
                font: Tokens.bodyFont
                color: Tokens.quicklookSecondaryText
            }
            Text {
                visible: quickLook.modifiedText !== ""
                text: qsTr("Modified: %1").arg(quickLook.modifiedText)
                font: Tokens.bodyFont
                color: Tokens.quicklookSecondaryText
            }
        }
    }
}
