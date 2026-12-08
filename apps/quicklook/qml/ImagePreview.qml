import QtQuick
import QtQuick.Window
import ShelfKit

// Images (every Qt image format; HEIC/AVIF/JXL when kimageformats is installed). The panel is sized to the
// picture, so it fills the content area; Rotate turns it in quarter steps.
RoundedClip {
    id: root
    property var window
    Image {
        id: img
        anchors.centerIn: parent
        width: root.window && root.window.sideways ? parent.height : parent.width
        height: root.window && root.window.sideways ? parent.width : parent.height
        rotation: root.window ? -90 * root.window.rotationSteps : 0
        source: quickLook.url
        asynchronous: true
        autoTransform: true
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        sourceSize: Qt.size(Screen.width * Screen.devicePixelRatio, Screen.height * Screen.devicePixelRatio)
        onStatusChanged: if (status === Image.Ready && root.window) root.window.natural = Qt.size(implicitWidth, implicitHeight)
    }
    GenericPreview {
        anchors.fill: parent
        visible: img.status === Image.Error
    }
}
