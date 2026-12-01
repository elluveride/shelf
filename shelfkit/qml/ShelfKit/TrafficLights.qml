import QtQuick
import ShelfKit

// Traffic lights (IDEA.md 5.3): 12 px, centres 20 px apart, first centre 20 px from the left edge.
// Glyphs on group hover; grey when the window is inactive. shelf-decoration draws the same thing
// in C++ from shelf_tokens.h for third-party windows.
Item {
    id: root
    property bool active: true
    signal closeClicked()
    signal minimizeClicked()
    signal zoomClicked(bool option)

    readonly property real d: Tokens.trafficLightDiameter
    width: Tokens.trafficLightFirstCenterX + 2 * Tokens.trafficLightSpacing + d / 2
    height: d

    HoverHandler { id: hover }

    Repeater {
        model: [
            { c: Tokens.trafficClose, glyph: "\u00d7", act: 0 },
            { c: Tokens.trafficMinimize, glyph: "\u2212", act: 1 },
            { c: Tokens.trafficZoom, glyph: "+", act: 2 }
        ]
        delegate: Rectangle {
            required property var modelData
            required property int index
            x: Tokens.trafficLightFirstCenterX + index * Tokens.trafficLightSpacing - root.d / 2
            width: root.d; height: root.d; radius: root.d / 2
            color: root.active || hover.hovered ? modelData.c : Tokens.trafficInactive
            border.width: 0.5
            border.color: Qt.rgba(0, 0, 0, 0.12)
            Text {
                anchors.centerIn: parent
                visible: hover.hovered
                text: modelData.glyph
                color: Qt.rgba(0, 0, 0, 0.55)
                font.pixelSize: 10
                font.weight: Font.Bold
            }
            TapHandler {
                onTapped: (pt, button) => {
                    if (modelData.act === 0) root.closeClicked()
                    else if (modelData.act === 1) root.minimizeClicked()
                    else root.zoomClicked(pt.modifiers & Qt.AltModifier)
                }
            }
        }
    }
}
