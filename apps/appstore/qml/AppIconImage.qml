import QtQuick
import ShelfKit

// App icon from the catalog (local cached PNG or a remote URL, loaded asynchronously). Falls back to the shell's
// icon provider by app id: installed Flatpaks export their icon into the theme, anything else gets the generic icon.
Item {
    id: root
    property string appId
    property string source
    property real size: Tokens.appStoreAppRowIcon
    width: size; height: size

    Image {
        id: img
        anchors.fill: parent
        source: root.source
        visible: status === Image.Ready
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        mipmap: true
    }
    AppIcon {
        anchors.fill: parent
        visible: img.status !== Image.Ready && img.status !== Image.Loading
        name: visible ? root.appId : ""
        size: root.size
    }
}
