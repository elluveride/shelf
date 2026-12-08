import QtQuick
import ShelfKit
import ShelfFinder

// A Finder item's icon at any size: app icon (Applications), folder (with its well-known-folder glyph, like
// Golden Gate's Desktop/Documents/Downloads folders), a lazy KIO thumbnail (image://thumb, only requested while the
// delegate exists) or the document icon with the file's extension.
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
    width: size; height: size

    readonly property string glyph: isDir ? Places.folderGlyph(path) : ""
    readonly property bool showThumb: thumbable && thumb.status === Image.Ready
    readonly property bool small: size <= 24

    AppIcon {
        visible: fi.appIcon !== ""
        anchors.centerIn: parent
        name: fi.appIcon
        size: fi.size
    }
    // folders: the folder icon from the asset pack/placeholders, with the glyph embossed on it
    AppIcon {
        id: folderIcon
        visible: fi.isDir && fi.appIcon === ""
        anchors.centerIn: parent
        name: fi.isDir ? "folder" : ""
        size: fi.size
    }
    SFSymbol {
        visible: folderIcon.visible && fi.glyph !== "" && !fi.small
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: fi.size * 0.06
        name: fi.glyph
        pointSize: fi.size * 0.27
        color: Tokens.finderFolderGlyph
    }
    Image {
        id: thumb
        visible: fi.showThumb
        anchors.centerIn: parent
        width: fi.size; height: fi.size
        source: fi.thumbable && fi.url ? "image://thumb/" + encodeURIComponent(fi.url) + "?s=" + Math.ceil(fi.size * 2) + "&m=" + encodeURIComponent(fi.mime) : ""
        sourceSize: Qt.size(Math.ceil(fi.size * 2), Math.ceil(fi.size * 2))
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
    }
    Rectangle {   // thin rim around image thumbnails (Finder draws one so white images don't vanish)
        visible: fi.showThumb && !fi.small
        anchors.centerIn: parent
        width: thumb.paintedWidth + 2; height: thumb.paintedHeight + 2
        color: "transparent"
        border.width: 1
        border.color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(0, 0, 0, 0.14)
        radius: 2
    }
    // documents without a preview
    Loader {
        active: !fi.isDir && fi.appIcon === "" && !fi.showThumb
        anchors.centerIn: parent
        sourceComponent: fi.small ? miniDoc : bigDoc
    }
    Component { id: bigDoc; DocIcon { fileName: fi.name; size: fi.size } }
    Component {
        id: miniDoc
        Item {   // cheap 16-24 pt sheet for list/column rows (thousands of rows scroll through these)
            width: fi.size; height: fi.size
            Rectangle {
                anchors.centerIn: parent
                width: Math.round(fi.size * 0.66); height: Math.round(fi.size * 0.84)
                radius: 1.5
                color: "#fdfdfd"
                border.width: 1
                border.color: Qt.rgba(0, 0, 0, 0.22)
                Rectangle {
                    anchors.right: parent.right; anchors.top: parent.top
                    width: parent.width * 0.32; height: width
                    color: "#e4e4e6"
                    border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.18)
                }
            }
        }
    }
}
