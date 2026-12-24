import QtQuick
import ShelfKit

// The 64 bits of the Programmer calculator in two rows, groups of four; a click turns one over.
Item {
    id: view
    property string bits      // 64 characters, the highest first
    signal toggled(int bit)   // 0 = the lowest
    height: 2 * Tokens.calculatorBitRow
    readonly property real pitch: width / 35   // 32 bits and 7 half gaps, rounded down

    Repeater {
        model: 64
        delegate: Item {
            id: cell
            required property int index
            readonly property int bit: 63 - index
            readonly property int col: index % 32
            readonly property bool on: view.bits.charAt(index) === "1"
            objectName: "bit" + bit
            x: (col + Math.floor(col / 4) * 3 / 7) * view.pitch
            y: Math.floor(index / 32) * Tokens.calculatorBitRow
            width: view.pitch; height: Tokens.calculatorBitRow
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: cell.on ? "1" : "0"
                font.family: Tokens.fontFamilyText
                font.pixelSize: Tokens.calculatorBitFontSize
                font.features: { "tnum": 1 }
                color: cell.on ? Tokens.calculatorDisplayText : Tokens.calculatorBitOff
            }
            Text {   // which bit this is
                visible: cell.bit % 16 === 0 || cell.bit % 32 === 31
                anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                text: cell.bit
                font.family: Tokens.fontFamilyText
                font.pixelSize: Tokens.calculatorBitLabelFontSize
                color: Tokens.labelSecondary
            }
            TapHandler { onTapped: view.toggled(cell.bit) }
        }
    }
}
