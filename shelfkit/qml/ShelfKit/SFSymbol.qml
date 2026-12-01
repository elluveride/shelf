import QtQuick
import QtQuick.Effects
import ShelfKit

// SF Symbols-style icon (IDEA.md 4.1). Recolourable template image, sized to the text it sits beside.
// `shelf-assets symbols` greps for `SFSymbol { name: "..." }` to build the export list, so keep
// `name` a string literal where possible.
Item {
    id: root
    property string name
    property color color: Tokens.labelPrimary
    property real pointSize: 13
    implicitWidth: pointSize * 1.25
    implicitHeight: pointSize * 1.25

    Image {
        id: img
        anchors.fill: parent
        source: root.name ? AssetPaths.symbol(root.name) : ""
        sourceSize: Qt.size(width * 2, height * 2)
        fillMode: Image.PreserveAspectFit
        smooth: true
        visible: false
    }
    MultiEffect {
        anchors.fill: img
        source: img
        colorization: 1.0
        colorizationColor: root.color
        brightness: 1.0
    }
}
