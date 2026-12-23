import QtQuick
import ShelfKit
import ShelfFinder

// A Finder item's icon at any size: app icon (Applications), folder, drive or server (AssetPaths.folderIcon: the
// Desktop, Documents, Downloads folders carry their symbol), a lazy KIO thumbnail (image://thumb, only requested while
// the delegate exists) or the document icon of its type (AssetPaths.docIcon).
// Views create thousands of these while scrolling, so the item is kept flat: one Image for the icon itself (all of
// a folder's files share a few cached textures), and the glyph/thumbnail only exist when needed.
Item {
    id: fi
    property string url
    property string name
    property string path
    property string mime
    property string appIcon
    property bool isDir: false
    property string iconName        // the file manager's name for a folder or place ("network-server", "folder-music")
    property bool isLink: false
    property bool thumbable: false
    property real size: 64
    // views pass Screen.devicePixelRatio once instead of every icon creating a Screen attached object
    property real dpr: Qt.application.screens.length > 0 ? Qt.application.screens[0].devicePixelRatio : 1
    width: size; height: size

    readonly property bool small: size <= 24
    // set by the thumbnail itself (a binding into the Loader's item ran against half-destroyed items while views
    // recycled delegates); a 1x1 image means "no preview" (thumbnails.cpp): keep the icon then
    property bool thumbReady: false
    readonly property bool showThumb: thumbLoader.active && thumbReady
    // decode at 2x the device size, rounded up to a power of two so nearby sizes share a texture
    readonly property int decodeSize: {
        const px = size * dpr * 2
        let b = 32
        while (b < px && b < 1024) b *= 2
        return b
    }

    Image {
        id: base
        visible: !fi.showThumb
        anchors.centerIn: parent
        width: fi.size; height: fi.size
        source: AssetPaths.iconRevision < 0 ? ""
              : fi.appIcon !== "" ? AssetPaths.icon(fi.appIcon, Tokens.darkIcons)
              : fi.isDir ? AssetPaths.icon(AssetPaths.folderIcon(fi.path, fi.iconName), Tokens.darkIcons, true)
              : AssetPaths.docIcon(fi.name, fi.mime, !fi.small)
        sourceSize: Qt.size(fi.decodeSize, fi.decodeSize)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        retainWhileLoading: true
    }
    Image {   // an alias: the arrow in the corner, like Finder's
        visible: fi.isLink
        source: fi.isLink ? "image://symbol/alias.badge" : ""
        x: fi.small ? 0 : fi.size * 0.06
        y: fi.size - height - (fi.small ? 0 : fi.size * 0.06)
        width: Math.round(fi.size * (fi.small ? 0.5 : 0.30)); height: width
        sourceSize: Qt.size(Math.ceil(width * fi.dpr * 2), Math.ceil(width * fi.dpr * 2))
        asynchronous: true
        smooth: true
        mipmap: true
    }
    Loader {
        id: thumbLoader
        active: fi.thumbable && fi.url !== ""
        anchors.fill: parent
        sourceComponent: Image {
            id: thumb
            source: "image://thumb/" + encodeURIComponent(fi.url) + "?s=" + Math.ceil(fi.size * fi.dpr * 2) + "&m=" + encodeURIComponent(fi.mime)
            sourceSize: Qt.size(Math.ceil(fi.size * fi.dpr * 2), Math.ceil(fi.size * fi.dpr * 2))
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            cache: true
            smooth: true
            mipmap: true
            readonly property bool real: status === Image.Ready && implicitWidth > 1
            onRealChanged: fi.thumbReady = real
            Component.onCompleted: fi.thumbReady = real
            Component.onDestruction: fi.thumbReady = false
            Rectangle {   // thin rim around image thumbnails (Finder draws one so white images don't vanish)
                visible: thumb.real && !fi.small
                anchors.centerIn: parent
                width: thumb.paintedWidth + 2; height: thumb.paintedHeight + 2
                color: "transparent"
                border.width: 1
                border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(0, 0, 0, 0.14)
                radius: 2
            }
        }
    }
}
