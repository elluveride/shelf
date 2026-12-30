import QtQuick
import ShelfKit

// App icon from the catalog. An app Shelf has its own icon for shows that one, a cached catalog PNG goes through the
// icon provider, which fits it to the macOS shape; only an icon still on the web is shown as it comes.
Item {
    id: root
    property string appId
    property string source
    property real size: Tokens.appStoreAppRowIcon
    width: size; height: size
    // a package without a picture: a box in its source's colour, unless Shelf has an icon of that name
    readonly property string packageName: /^(arch|aur):/.test(appId) && appId !== "arch:system" ? appId.replace(/^[a-z]+:/, "").replace(/^.*\//, "") : ""
    readonly property bool box: packageName !== "" && source === "" && !AssetPaths.hasIcon(packageName)
    readonly property string localFile: source.startsWith("file://") ? decodeURIComponent(source.slice(7)) : source.startsWith("/") ? source : ""
    readonly property string icon: appId === "arch:system" ? "org.shelf.settings" : AssetPaths.appIcon(packageName || appId, localFile)     // the file itself for an app Shelf doesn't know
    readonly property bool remote: source !== "" && localFile === "" && icon === appId && !AssetPaths.hasIcon(appId)

    Image {
        id: img
        anchors.centerIn: parent
        width: root.size * 824 / 1024; height: width     // the icon grid's body, like its neighbours
        source: root.remote ? root.source : ""
        visible: status === Image.Ready
        sourceSize: Qt.size(root.size * 2, root.size * 2)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        mipmap: true
    }
    Rectangle {
        visible: root.box
        anchors.centerIn: parent
        width: root.size * 824 / 1024; height: width
        radius: width * Tokens.appStoreTileRadius
        color: root.appId.startsWith("aur:") ? Tokens.appStoreTileAur : Tokens.appStoreTileArch
        SFSymbol { anchors.centerIn: parent; name: "shippingbox.fill"; pointSize: parent.width * Tokens.appStoreTileGlyph; color: "white" }
    }
    AppIcon {
        anchors.fill: parent
        visible: !root.box && (!root.remote || img.status === Image.Error)
        name: visible ? root.icon : ""
        size: root.size
    }
}
