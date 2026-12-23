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
    property real maxSize: size     // decode size (see AppIcon): magnification scales, never re-decodes
    width: size; height: size
    readonly property bool showThumb: fi.isImage && thumb.status === Image.Ready
    readonly property real radius: Math.max(2, fi.size * 0.07)

    // a picture that is still being written (a new screenshot, a copy) can't be decoded yet: look again
    property double stamp: 0        // its modification time
    onStampChanged: if (isImage) { again.tries = 0; again.restart() }
    Timer { id: again; property int tries: 0; interval: 400 }
    Image {
        id: thumb
        visible: false                       // drawn through the rounded mask below
        anchors.centerIn: parent
        width: fi.size; height: fi.size
        source: fi.isImage && !again.running ? fi.url : ""
        onStatusChanged: if (status === Image.Error && again.tries < 5) { ++again.tries; again.restart() }
        sourceSize: Qt.size(Math.max(fi.size, fi.maxSize) * 2, Math.max(fi.size, fi.maxSize) * 2)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        retainWhileLoading: true
        cache: false
    }
    Loader {   // the mask and the shadow are offscreen layers: only for a thumbnail that is there
        active: fi.showThumb
        anchors.fill: parent
        sourceComponent: masked
    }
    Component { id: masked; Item {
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
    } }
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
        maxSize: fi.maxSize
    }
    DocIcon {
        visible: !fi.showThumb && !fi.isFolder
        anchors.centerIn: parent
        fileName: fi.fileName
        size: fi.size
    }
}
