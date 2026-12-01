import QtQuick

// App icon at any size via the appicon provider (asset pack -> placeholder -> icon theme).
Image {
    property string name
    property real size: 48
    width: size; height: size
    source: name ? "image://appicon/" + name : ""
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio * 2), Math.ceil(size * Screen.devicePixelRatio * 2))
    fillMode: Image.PreserveAspectFit
    smooth: true
    mipmap: true
    asynchronous: true   // icon decode runs on the image-provider thread; never blocks a frame
}
