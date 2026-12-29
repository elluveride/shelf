import QtQuick
import QtQuick.Shapes
import ShelfKit

// Theme colour dot (24 pt). "multicolor" is a colour wheel; the selected dot gets an accent ring and its name.
Item {
    id: dot
    property string name
    property color color
    property bool selected: false
    signal clicked()
    width: Tokens.settingsColorDot; height: width

    Rectangle {
        visible: dot.selected
        anchors.centerIn: parent
        width: parent.width + 8; height: width; radius: width / 2
        color: "transparent"
        border.width: 2.5
        border.color: Window.active ? Tokens.accent : Tokens.controlAccentInactive
    }
    Rectangle {
        visible: dot.name !== "multicolor"
        anchors.fill: parent
        radius: width / 2
        color: dot.color
        Rectangle { anchors.fill: parent; radius: width / 2; color: "transparent"; border.width: 0.5; border.color: Qt.rgba(0, 0, 0, 0.08) }   // over the colour, not instead of it
    }
    Shape {
        visible: dot.name === "multicolor"
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: 0
            fillGradient: ConicalGradient {
                centerX: dot.width / 2; centerY: dot.height / 2; angle: 90
                GradientStop { position: 0.0; color: "#FF3B30" }
                GradientStop { position: 0.17; color: "#FF9500" }
                GradientStop { position: 0.33; color: "#FFCC00" }
                GradientStop { position: 0.5; color: "#28CD41" }
                GradientStop { position: 0.67; color: "#007AFF" }
                GradientStop { position: 0.83; color: "#AF52DE" }
                GradientStop { position: 1.0; color: "#FF3B30" }
            }
            PathAngleArc { centerX: dot.width / 2; centerY: dot.height / 2; radiusX: dot.width / 2; radiusY: dot.height / 2; startAngle: 0; sweepAngle: 360 }
        }
    }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: dot.clicked() }
}
