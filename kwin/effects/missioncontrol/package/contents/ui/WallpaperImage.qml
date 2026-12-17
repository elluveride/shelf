import QtQuick

// Shelf's wallpaper in the Mission Control scene: the copy decoded before this open (`ready`, a pixmap-cache hit, so
// the very first frame has it) under the copy re-read at this open (`fresh`, async; the shell may have changed the
// wallpaper or its light/dark frame since). Both come from main.qml's preloads with identical size/fill/url.
Item {
    id: wp
    property url ready
    property url fresh
    property size sourceSize
    property bool smooth: true
    Image {
        anchors.fill: parent
        source: wp.ready
        fillMode: Image.PreserveAspectCrop
        sourceSize: wp.sourceSize
        smooth: wp.smooth
        asynchronous: true
        visible: freshImage.status !== Image.Ready
    }
    Image {
        id: freshImage
        anchors.fill: parent
        source: wp.fresh
        fillMode: Image.PreserveAspectCrop
        sourceSize: wp.sourceSize
        smooth: wp.smooth
        asynchronous: true
        visible: status === Image.Ready
    }
}
