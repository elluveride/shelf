import QtQuick
import ShelfKit

// The icon of an app, folder or place at any size (shelfkit/src/icons.h says what a name resolves to).
Image {
    property string name
    property real size: 48
    // Largest size this icon will be drawn at (the Dock passes its magnified size). The decode size is derived from
    // this, not from `size`, so animating `size` (magnification, Dock resize) scales the same texture instead of
    // re-decoding the icon every frame: each new sourceSize used to drop the image while the async decode ran, and
    // the icons flickered under the pointer.
    property real maxSize: size
    property bool glass: false       // on the Dock's glass: the Clear and Tinted styles let it through
    width: size; height: size
    // Icon & widget style "Dark" asks for the <name>-dark variant first (macOS 26+), falling back to the default.
    // Dark Mode alone doesn't change icons (Apple: the default icon style keeps developer colours).
    source: AssetPaths.iconRevision >= 0 && name ? AssetPaths.icon(name, Tokens.darkIcons, false, glass) : ""
    // Decode at 2x the device size, rounded up to a power of two so small size changes keep the same texture.
    readonly property int decodeSize: {
        const px = Math.max(size, maxSize) * Screen.devicePixelRatio * 2
        let b = 32
        while (b < px && b < 1024) b *= 2
        return b
    }
    sourceSize: Qt.size(decodeSize, decodeSize)
    fillMode: Image.PreserveAspectFit
    smooth: true
    mipmap: true
    asynchronous: true       // icon decode runs on the image-provider thread; never blocks a frame
    retainWhileLoading: true // when the decode size does change, keep the old texture until the new one is ready
}
