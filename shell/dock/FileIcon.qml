import QtQuick
import QtQuick.Effects
import ShelfKit

// A file as macOS shows it in stacks: images, videos and PDFs as a Quick Look-style thumbnail (fills the slot's width,
// rounded, thin light rim; ref stacks-gg-fan-crop), folders as the folder icon, everything else as a document icon.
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
    // a frame of a video, a PDF's first page: made once on a worker thread (shelfkit/src/filethumb.h)
    readonly property bool hasPreview: !isImage && /^(video-|application-pdf|x-office-document-pdf)/.test(iconName)
    readonly property bool showThumb: (fi.isImage || fi.hasPreview) && thumb.status === Image.Ready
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
        source: fi.isImage && !again.running ? fi.url
              : fi.hasPreview && fi.size >= 24 ? "image://filethumb/" + encodeURIComponent(fi.path) + "?t=" + fi.stamp : ""
        onStatusChanged: if (fi.isImage && status === Image.Error && again.tries < 5) { ++again.tries; again.restart() }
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
    // everything else: the folder (with its symbol for Documents, Downloads ...), a launcher's app, or the document icon
    readonly property string path: { const u = String(url); return u.startsWith("file://") ? decodeURIComponent(u.slice(7)) : "" }
    readonly property bool isLauncher: !isFolder && path.endsWith(".desktop")
    AppIcon {
        visible: fi.isFolder || fi.isLauncher
        anchors.centerIn: parent
        name: fi.isFolder ? AssetPaths.folderIcon(fi.path) : fi.isLauncher ? AssetPaths.desktopFileIcon(fi.path) : ""
        size: fi.size
        maxSize: fi.maxSize
    }
    Image {
        visible: !fi.showThumb && !fi.isFolder && !fi.isLauncher
        anchors.centerIn: parent
        width: fi.size; height: fi.size
        // the stack's MIME icon name ("text-x-makefile") stands in for the type of a file without an extension
        source: AssetPaths.iconRevision >= 0 && visible && fi.fileName !== "" ? AssetPaths.docIcon(fi.fileName, fi.iconName.replace("-", "/"), fi.size >= 24) : ""
        readonly property int decode: { let b = 32; while (b < Math.max(fi.size, fi.maxSize) * Screen.devicePixelRatio * 2 && b < 1024) b *= 2; return b }
        sourceSize: Qt.size(decode, decode)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        asynchronous: true
        retainWhileLoading: true
    }
}
