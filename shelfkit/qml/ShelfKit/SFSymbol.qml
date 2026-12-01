import QtQuick
import ShelfKit

// SF Symbols-style icon (IDEA.md 4.1). Rendered by the `symbol` image provider: the asset pack's exported
// SF Symbol if present, else Shelf's own stand-in, recoloured and rasterised at device resolution.
// Keep `name` a string literal where possible: `shelf-assets symbols` greps for it to build the export list.
Image {
    id: root
    property string name
    property color color: Tokens.labelPrimary
    property real pointSize: 13
    width: Math.round(pointSize * 1.25)
    height: width
    source: name ? AssetPaths.symbol(name, color) : ""
    sourceSize: Qt.size(width * Screen.devicePixelRatio * 2, height * Screen.devicePixelRatio * 2)
    fillMode: Image.PreserveAspectFit
    smooth: true
    asynchronous: false
    cache: true
}
