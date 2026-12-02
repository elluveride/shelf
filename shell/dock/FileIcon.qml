import QtQuick
import QtQuick.Effects
import ShelfKit

// A file as macOS shows it in stacks: images as a Quick Look-style thumbnail (fills the slot's width, rounded,
// thin light rim; ref stacks-gg-fan-crop), folders as the folder icon, everything else as a document icon.
Item {
    id: fi
    property url url
    property string iconName
    property bool isImage: false
    property string fileName
    readonly property bool isFolder: iconName === "folder"
    property real size: 48
    width: size; height: size
    readonly property bool showThumb: fi.isImage && thumb.status === Image.Ready
    readonly property real radius: Math.max(2, fi.size * 0.07)

    Image {
        id: thumb
        visible: false                       // drawn through the rounded mask below
        anchors.centerIn: parent
        width: fi.size; height: fi.size
        source: fi.isImage ? fi.url : ""
        sourceSize: Qt.size(fi.size * 2, fi.size * 2)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        cache: false
    }
    Item {
        id: mask
        visible: false
        layer.enabled: true
        width: thumb.width; height: thumb.height
        Rectangle {
            anchors.centerIn: parent
            width: thumb.paintedWidth; height: thumb.paintedHeight
            radius: fi.radius
            color: "black"
        }
    }
    MultiEffect {
        visible: fi.showThumb
        anchors.centerIn: parent
        width: thumb.width; height: thumb.height
        source: thumb
        maskEnabled: true
        maskSource: mask
        shadowEnabled: true
        shadowOpacity: 0.35
        shadowBlur: 0.4
        shadowVerticalOffset: 1
    }
    Rectangle {   // the light rim
        visible: fi.showThumb
        anchors.centerIn: parent
        width: thumb.paintedWidth; height: thumb.paintedHeight
        radius: fi.radius
        color: "transparent"
        border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.55)
    }
    AppIcon {   // folders use Shelf's macOS folder icon
        visible: fi.isFolder
        anchors.centerIn: parent
        name: "folder"
        size: fi.size
    }
    DocIcon {
        visible: !fi.showThumb && !fi.isFolder
        anchors.centerIn: parent
        fileName: fi.fileName
        size: fi.size
    }
}
