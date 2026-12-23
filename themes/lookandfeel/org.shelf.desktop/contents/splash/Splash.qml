import QtQuick
import QtCore

// Login splash for the Shelf session (ksplashqml loads this as the Look-and-Feel's "splashmainscript").
// macOS goes straight from the login window to the desktop, so the splash is just the desktop wallpaper: the shell
// publishes the current one at ~/.cache/shelf/lock-wallpaper and tells ksplash "desktop" once its desktop, menu bar
// and Dock are drawn over the same picture, so the hand-over is invisible. Black (macOS's login backdrop) until the
// image is decoded or when there is no wallpaper yet (first login).
Rectangle {
    id: root
    color: "black"
    property int stage   // set by ksplashqml; unused, nothing here depends on progress

    Image {
        anchors.fill: parent
        source: StandardPaths.writableLocation(StandardPaths.GenericCacheLocation) + "/shelf/lock-wallpaper"
        fillMode: Image.PreserveAspectCrop    // as the desktop draws it (shell/desktop/Desktop.qml)
        sourceSize: Qt.size(root.width * Screen.devicePixelRatio, root.height * Screen.devicePixelRatio)
        asynchronous: true
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 }   // motion.fadeMs (test_motion.py) }
    }
}
