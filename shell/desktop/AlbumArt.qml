import QtQuick
import QtQuick.Effects
import QtQuick.Window
import ShelfKit
import ShelfShell

// The shown player's artwork with round corners (Now Playing widget, Control Center). Without a picture, or with one that
// can't be read, a note on a plain tile. The old picture stays while the next one is decoded.
Rectangle {
    id: art
    property bool has: Media.available
    property url picture: Media.artUrl
    property string app: Media.identity
    property color ink: Tokens.ccLabelDim
    property real dim: 1
    signal clicked()
    property bool clickable: false
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Open %1").arg(art.app || "Music")
    SFSymbol {
        anchors.centerIn: parent
        visible: !cover.shown
        name: "music.note"
        pointSize: Math.round(art.width * 0.38)
        color: art.ink
    }
    Image {
        id: cover
        readonly property bool shown: status === Image.Ready || (status === Image.Loading && implicitWidth > 0)
        anchors.fill: parent
        visible: false
        source: art.has ? art.picture : ""
        sourceSize: Qt.size(art.width * Screen.devicePixelRatio, art.width * Screen.devicePixelRatio)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        retainWhileLoading: true
    }
    Item {
        id: mask
        anchors.fill: parent
        visible: false
        layer.enabled: true
        Rectangle { anchors.fill: parent; radius: art.radius; color: "black" }
    }
    MultiEffect {
        anchors.fill: parent
        visible: cover.shown
        source: cover
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
        opacity: art.dim
    }
    MouseArea { anchors.fill: parent; enabled: art.clickable; onClicked: art.clicked() }
}
