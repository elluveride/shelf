import QtQuick
import QtQuick.Shapes
import ShelfKit

// A macOS document icon: a white sheet with a folded top-right corner and the file's extension
// printed on it (what Finder shows for files without a Quick Look thumbnail or app-specific icon).
Item {
    id: doc
    property string fileName
    property real size: 48
    width: size; height: size
    readonly property string ext: {
        const i = fileName.lastIndexOf(".")
        return i > 0 && i < fileName.length - 1 ? fileName.slice(i + 1).toUpperCase().slice(0, 5) : ""
    }
    // the sheet is ~0.62 x 0.80 of the icon canvas (macOS document icon grid)
    readonly property real w: size * 0.62
    readonly property real h: size * 0.80
    readonly property real x0: (size - w) / 2
    readonly property real y0: (size - h) / 2
    readonly property real fold: w * 0.30
    readonly property real r: size * 0.035
    Shape {
        anchors.fill: parent
        layer.enabled: true
        layer.samples: 4
        ShapePath {   // sheet
            fillColor: "#fdfdfd"
            strokeColor: Qt.rgba(0, 0, 0, 0.18)
            strokeWidth: Math.max(0.5, doc.size / 96)
            startX: doc.x0 + doc.r; startY: doc.y0
            PathLine { x: doc.x0 + doc.w - doc.fold; y: doc.y0 }
            PathLine { x: doc.x0 + doc.w; y: doc.y0 + doc.fold }
            PathLine { x: doc.x0 + doc.w; y: doc.y0 + doc.h - doc.r }
            PathQuad { x: doc.x0 + doc.w - doc.r; y: doc.y0 + doc.h; controlX: doc.x0 + doc.w; controlY: doc.y0 + doc.h }
            PathLine { x: doc.x0 + doc.r; y: doc.y0 + doc.h }
            PathQuad { x: doc.x0; y: doc.y0 + doc.h - doc.r; controlX: doc.x0; controlY: doc.y0 + doc.h }
            PathLine { x: doc.x0; y: doc.y0 + doc.r }
            PathQuad { x: doc.x0 + doc.r; y: doc.y0; controlX: doc.x0; controlY: doc.y0 }
        }
        ShapePath {   // folded corner
            fillColor: "#e4e4e6"
            strokeColor: Qt.rgba(0, 0, 0, 0.18)
            strokeWidth: Math.max(0.5, doc.size / 96)
            startX: doc.x0 + doc.w - doc.fold; startY: doc.y0
            PathLine { x: doc.x0 + doc.w - doc.fold; y: doc.y0 + doc.fold - doc.r }
            PathQuad { x: doc.x0 + doc.w - doc.fold + doc.r; y: doc.y0 + doc.fold; controlX: doc.x0 + doc.w - doc.fold; controlY: doc.y0 + doc.fold }
            PathLine { x: doc.x0 + doc.w; y: doc.y0 + doc.fold }
            PathLine { x: doc.x0 + doc.w - doc.fold; y: doc.y0 }
        }
    }
    Loader {
        active: doc.visible && doc.ext !== "" && doc.size >= 24
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: doc.y0 + doc.h * 0.12 }
        sourceComponent: Text {
            text: doc.ext
            font.family: Tokens.fontFamilyText
            font.pixelSize: Math.max(6, doc.size * 0.13)
            font.weight: Font.DemiBold
            color: "#8e8e93"
        }
    }
}
