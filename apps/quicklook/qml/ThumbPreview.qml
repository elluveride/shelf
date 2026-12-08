import QtQuick
import QtQuick.Window
import ShelfKit

// PDF (and anything else KIO can thumbnail) without an in-process viewer: the first page via KIO PreviewJob.
Item {
    id: root
    property var window
    Image {
        id: thumb
        anchors.fill: parent
        source: "image://qlthumb/" + encodeURIComponent(quickLook.url.toString())
        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        visible: status === Image.Ready && implicitWidth > 1
    }
    GenericPreview {
        anchors.fill: parent
        visible: thumb.status === Image.Error || (thumb.status === Image.Ready && thumb.implicitWidth <= 1)
    }
}
