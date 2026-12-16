import QtQuick
import ShelfKit
import ShelfFinder

// A Finder item's icon at any size: app icon (Applications), folder (with its well-known-folder glyph, like
// Golden Gate's Desktop/Documents/Downloads folders), a lazy KIO thumbnail (image://thumb, only requested while the
// delegate exists) or the document icon with the file's extension (image://docicon).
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
    property bool thumbable: false
    property real size: 64
    // views pass Screen.devicePixelRatio once instead of every icon creating a Screen attached object
    property real dpr: Qt.application.screens.length > 0 ? Qt.application.screens[0].devicePixelRatio : 1
    width: size; height: size

    readonly property bool small: size <= 24
    readonly property string glyph: isDir && !small && appIcon === "" ? Places.folderGlyph(path) : ""
    // set by the thumbnail itself (a binding into the Loader's item ran against half-destroyed items while views
    // recycled delegates); a 1x1 image means "no preview" (thumbnails.cpp): keep the icon then
    property bool thumbReady: false
    readonly property bool showThumb: thumbLoader.active && thumbReady
    readonly property string ext: {
        if (isDir || appIcon !== "") return ""
        const i = name.lastIndexOf(".")
        return i > 0 && i < name.length - 1 ? name.slice(i + 1).toUpperCase().slice(0, 5) : ""
    }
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
        source: fi.appIcon !== "" ? "image://appicon/" + fi.appIcon + (Tokens.darkIcons ? "?dark=1" : "")
              : fi.isDir ? "image://appicon/folder?full=1" + (Tokens.darkIcons ? "&dark=1" : "")
              : "image://docicon/" + encodeURIComponent(fi.ext)
                + "?label=" + (fi.small ? "0" : "1")
                + "&sheet=" + encodeURIComponent(String(Tokens.finderDocSheet))
                + "&fold=" + encodeURIComponent(String(Tokens.finderDocFold))
                + "&stroke=" + encodeURIComponent(String(Tokens.finderDocStroke))
                + "&text=" + encodeURIComponent(String(Tokens.finderDocText))
                + "&font=" + encodeURIComponent(Tokens.fontFamilyText)
        sourceSize: Qt.size(fi.decodeSize, fi.decodeSize)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        retainWhileLoading: true
    }
    Loader {   // well-known folders: the glyph embossed on the folder
        active: fi.glyph !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: fi.size * 0.06
        sourceComponent: SFSymbol {
            name: fi.glyph
            pointSize: fi.size * 0.27
            color: Tokens.finderFolderGlyph
        }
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
