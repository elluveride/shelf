import QtQuick
import ShelfKit
import ShelfSettings

// Mouse / Trackpad header (Golden Gate): the device drawn on the left, a small picture of the desktop on the right.
Row {
    id: art
    property string kind: "mouse"   // "mouse" | "trackpad"
    width: parent ? parent.width : 0
    height: Tokens.settingsDeviceArtHeight
    spacing: Tokens.settingsGroupGap
    readonly property real half: (width - spacing) / 2

    Rectangle {
        width: art.half; height: art.height
        radius: Tokens.settingsDeviceArtRadius
        color: Tokens.settingsGroup
        Rectangle {   // the device outline
            anchors.centerIn: parent
            width: art.kind === "mouse" ? art.height * 0.32 : art.height * 0.68
            height: art.kind === "mouse" ? art.height * 0.56 : art.height * 0.5
            radius: art.kind === "mouse" ? width / 2 : Tokens.settingsDeviceArtRadius / 2
            color: Tokens.settingsControl
            border.width: 2
            border.color: Tokens.labelTertiary
            Rectangle {   // where you touch
                width: 8; height: 8; radius: 4
                anchors.horizontalCenter: parent.horizontalCenter
                y: art.kind === "mouse" ? parent.height * 0.22 : parent.height * 0.35
                color: Tokens.accent
            }
        }
    }
    Rectangle {
        width: art.half; height: art.height
        radius: Tokens.settingsDeviceArtRadius
        color: Tokens.settingsGroup
        clip: true
        Image {
            anchors.fill: parent
            source: AssetPaths.wallpaper(ShellSettings.wallpaper, Tokens.dark)
            sourceSize: Qt.size(2 * art.half, 2 * art.height)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        Rectangle {   // a window on that desktop
            anchors.centerIn: parent
            width: parent.width * 0.62; height: parent.height * 0.6
            radius: 4
            color: Tokens.settingsContent
            opacity: 0.92
            Rectangle { width: parent.width; height: 6; radius: 4; color: Tokens.settingsGroup }
        }
    }
}
