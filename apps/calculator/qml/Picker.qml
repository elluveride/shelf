import QtQuick
import ShelfKit

// A small segmented picker above the Programmer keys (8 / 10 / 16, ASCII / Unicode).
Rectangle {
    id: pick
    property var labels: []
    property int current: 0
    signal picked(int index)
    width: Tokens.calculatorBasePickerWidth
    height: Tokens.calculatorBasePickerHeight
    radius: height / 2
    color: Tokens.calculatorToolButton
    Rectangle {
        x: pick.current * width
        width: parent.width / Math.max(1, pick.labels.length); height: parent.height
        radius: height / 2
        color: Tokens.calculatorDigitKey
        border.width: Tokens.dark ? 0 : 0.5
        border.color: Tokens.calculatorKeyStroke
    }
    Row {
        Repeater {
            model: pick.labels
            delegate: Item {
                required property string modelData
                required property int index
                width: pick.width / pick.labels.length; height: pick.height
                Text { anchors.centerIn: parent; text: parent.modelData; font: Tokens.subheadlineStyleFont; color: Tokens.calculatorDisplayText }
                TapHandler { onTapped: pick.picked(parent.index) }
            }
        }
    }
}
