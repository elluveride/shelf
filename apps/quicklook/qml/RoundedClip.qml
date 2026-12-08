import QtQuick
import QtQuick.Effects
import ShelfKit

// Clips its children to a rounded rectangle (content area corners, quicklook.contentRadius).
Item {
    id: clip
    default property alias content: inner.data
    property real radius: Tokens.quicklookContentRadius
    Item {
        id: inner
        anchors.fill: parent
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
    }
    Rectangle {
        id: mask
        anchors.fill: parent
        radius: clip.radius
        visible: false
        layer.enabled: true
    }
}
