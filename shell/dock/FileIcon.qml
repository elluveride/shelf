import QtQuick
import ShelfKit

// A file as macOS shows it in stacks: images as their thumbnail, everything else as its type icon.
Item {
    id: fi
    property url url
    property string iconName
    property bool isImage: false
    property string fileName
    readonly property bool isFolder: iconName === "folder"
    property real size: 48
    width: size; height: size
    Image {
        id: thumb
        visible: fi.isImage && status === Image.Ready
        anchors.centerIn: parent
        // thumbnails sit inside the icon grid (824/1024) with a thin white frame, like Finder/Quick Look
        width: Math.min(fi.size * 0.82, implicitWidth); height: Math.min(fi.size * 0.82, implicitHeight)
        source: fi.isImage ? fi.url : ""
        sourceSize: Qt.size(fi.size * 2, fi.size * 2)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        cache: false
        Rectangle {
            anchors.centerIn: parent
            width: thumb.paintedWidth + 4; height: thumb.paintedHeight + 4
            z: -1
            color: "white"
            radius: 2
        }
    }
    AppIcon {   // folders use Shelf's macOS folder icon
        visible: fi.isFolder
        anchors.centerIn: parent
        name: "folder"
        size: fi.size
    }
    DocIcon {
        visible: !thumb.visible && !fi.isFolder
        anchors.centerIn: parent
        fileName: fi.fileName
        size: fi.size
    }
}
