import QtQuick
import QtQuick.Shapes

// A Finder tag's coloured dot. With Settings > Accessibility > Display > Differentiate without color each colour has a shape of its
// own, plain enough for eight pixels.
Item {
    id: tag
    property string name: ""              // "Red"
    property color color: "transparent"
    property color edge: "transparent"
    property real edgeWidth: 0
    readonly property var points: Tokens.differentiateWithoutColor ? ({
        Orange: [[0.5, 0], [1, 1], [0, 1]],
        Yellow: [[0.05, 0.05], [0.95, 0.05], [0.95, 0.95], [0.05, 0.95]],
        Green: [[0.5, 0], [1, 0.5], [0.5, 1], [0, 0.5]],
        Blue: [[0, 0], [1, 0], [0.5, 1]],
        Purple: [[0.33, 0], [0.67, 0], [0.67, 0.33], [1, 0.33], [1, 0.67], [0.67, 0.67], [0.67, 1], [0.33, 1], [0.33, 0.67], [0, 0.67], [0, 0.33], [0.33, 0.33]]
    })[name] : undefined                  // Red and Gray stay round, Gray hollow
    readonly property bool hollow: Tokens.differentiateWithoutColor && name === "Gray"
    height: width
    Rectangle {
        visible: !tag.points
        anchors.fill: parent
        radius: width / 2
        color: tag.hollow ? "transparent" : tag.color
        border.width: tag.hollow ? Math.max(1.5, width / 5) : tag.edgeWidth
        border.color: tag.hollow ? tag.color : tag.edge
    }
    Loader {
        active: !!tag.points
        anchors.fill: parent
        sourceComponent: Shape {
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: tag.color
                strokeColor: tag.edge
                strokeWidth: tag.edgeWidth > 0 ? tag.edgeWidth : -1
                PathPolyline { path: tag.points.concat([tag.points[0]]).map((p) => Qt.point(p[0] * tag.width, p[1] * tag.height)) }
            }
        }
    }
}
