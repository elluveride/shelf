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
            // the same icons as Finder: the folder, or a sheet with the file's extension
            readonly property string ext: {
                const n = quickLook.fileName, i = n.lastIndexOf(".")
                return i > 0 && i < n.length - 1 ? n.slice(i + 1).toUpperCase().slice(0, 5) : ""
            }
            source: quickLook.kind === "folder" ? "image://appicon/folder?full=1" + (Tokens.darkIcons ? "&dark=1" : "")
                    : "image://docicon/" + encodeURIComponent(ext) + "?label=1"
                      + "&sheet=" + encodeURIComponent(String(Tokens.finderDocSheet))
                      + "&fold=" + encodeURIComponent(String(Tokens.finderDocFold))
                      + "&stroke=" + encodeURIComponent(String(Tokens.finderDocStroke))
                      + "&text=" + encodeURIComponent(String(Tokens.finderDocText))
                      + "&font=" + encodeURIComponent(Tokens.fontFamilyText)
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
