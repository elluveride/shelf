import QtQuick
import ShelfKit

// Content toolbar band: window drag area and, on pages reached from another page (product, category, See All),
// a round back button. Its fill fades in once the page scrolls under it.
Item {
    id: bar
    required property var window
    property real scrolled: 0
    height: Tokens.appStoreToolbarHeight

    Rectangle {
        anchors.fill: parent
        topRightRadius: Tokens.windowRadius
        color: Tokens.appStoreToolbarFill
        opacity: Math.min(1, Math.max(0, bar.scrolled / Tokens.appStoreToolbarFadeDistance))
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width; height: Tokens.appStoreHairline
            color: Tokens.separator
        }
    }
    WindowDragArea {
        window: bar.window
        anchors.fill: parent
    }
    Rectangle {
        id: back
        visible: bar.window.canGoBack
        x: Tokens.appStoreBackX
        anchors.verticalCenter: parent.verticalCenter
        width: Tokens.appStoreBackSize; height: width
        radius: width / 2
        color: backArea.pressed ? Tokens.appStoreGetButtonPressed : Tokens.appStoreGetButton
        SFSymbol {
            anchors.centerIn: parent
            name: "chevron.left"
            pointSize: Tokens.appStoreBackGlyph
            color: Tokens.labelPrimary
        }
        MouseArea {
            id: backArea
            objectName: "backButton"
            anchors.fill: parent
            onClicked: bar.window.back()
        }
    }
}
