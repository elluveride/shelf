// lens-shot.py: a picture, or with "board" a checkerboard, as the backdrop of the glass
import QtQuick
import QtQuick.Window
Window {
    visible: true; title: "backdrop"; width: Screen.width; height: Screen.height; flags: Qt.FramelessWindowHint; color: "#808080"
    Image { anchors.fill: parent; source: Qt.application.arguments[Qt.application.arguments.length - 1]; fillMode: Image.PreserveAspectCrop }
    Canvas {
        visible: Qt.application.arguments.includes("board"); anchors.fill: parent
        onPaint: { const c = getContext("2d"); for (let y = 0; y < height; y += 40) for (let x = 0; x < width; x += 40) { c.fillStyle = (x + y) / 40 % 2 ? "#f0f0f0" : "#2050a0"; c.fillRect(x, y, 40, 40) } }
    }
}
