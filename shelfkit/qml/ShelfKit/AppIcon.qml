import QtQuick
import ShelfKit

// App icon at any size via the appicon provider (asset pack -> placeholder -> icon theme).
Image {
    property string name
    property real size: 48
    width: size; height: size
    // Icon & widget style "Dark" asks for the <name>-dark variant first (macOS 26+), falling back to the default.
    // Dark Mode alone doesn't change icons (Apple: the default icon style keeps developer colours).
    source: name ? "image://appicon/" + name + (Tokens.darkIcons ? "?dark=1" : "") : ""
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio * 2), Math.ceil(size * Screen.devicePixelRatio * 2))
    fillMode: Image.PreserveAspectFit
    smooth: true
    mipmap: true
    asynchronous: true   // icon decode runs on the image-provider thread; never blocks a frame
}
