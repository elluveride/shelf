import QtQuick
import ShelfKit

// Convert in place of the display: two numbers, each with its unit, and the button that swaps the units. A click on the other
// number makes it the one that is typed.
Item {
    id: rows
    required property var converter
    readonly property var menu: unitMenu
    height: 2 * Tokens.calculatorConvertRow

    component Row_: Item {
        id: line
        required property int row
        readonly property bool typed: rows.converter.row === row
        readonly property string unit: row === 0 ? rows.converter.from : rows.converter.to
        readonly property string number: row === 0 ? rows.converter.upper : rows.converter.lower
        width: rows.width; height: Tokens.calculatorConvertRow
        Text {
            id: num
            objectName: "convert" + line.row
            anchors { left: parent.left; leftMargin: Tokens.calculatorConvertSwap + Tokens.calculatorKeyGap; right: unitButton.left; rightMargin: Tokens.calculatorKeyGap; verticalCenter: parent.verticalCenter }
            height: parent.height
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignVCenter
            text: line.number
            color: line.typed ? Tokens.calculatorDisplayText : Tokens.labelSecondary
            font.family: Tokens.fontFamilyDisplay
            font.pixelSize: Tokens.calculatorConvertFontSize
            font.weight: Tokens.calculatorDisplayFontWeight
            font.features: { "tnum": 1 }
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Tokens.calculatorConvertMinFontSize
            maximumLineCount: 1
            elide: Text.ElideRight
            Accessible.role: Accessible.Button
            Accessible.name: line.number + " " + rows.converter.name(line.unit)
            Accessible.onPressAction: rows.converter.row = line.row
            TapHandler { onTapped: rows.converter.row = line.row }
        }
        Item {
            id: unitButton
            objectName: "unit" + line.row
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: Tokens.calculatorConvertUnit; height: Tokens.calculatorBasePickerHeight
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: rows.converter.name(line.unit)
            Accessible.onPressAction: unitMenu.openAt(unitButton, line.row)
            Rectangle {
                anchors.fill: parent; radius: height / 2
                color: unitTap.pressed ? Tokens.calculatorKeyPressed : Tokens.calculatorToolButton
            }
            SFSymbol {
                id: arrows
                anchors { right: parent.right; rightMargin: Tokens.calculatorKeyGap; verticalCenter: parent.verticalCenter }
                name: "chevron.up.chevron.down"
                pointSize: Tokens.calculatorWordFontSize - 2
                color: Tokens.labelSecondary
            }
            Text {
                anchors { left: parent.left; leftMargin: Tokens.calculatorKeyGap; right: arrows.left; verticalCenter: parent.verticalCenter }
                text: rows.converter.symbol(line.unit)
                horizontalAlignment: Text.AlignHCenter
                font.family: Tokens.fontFamilyText
                font.pixelSize: Tokens.calculatorBitFontSize
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Tokens.calculatorBitLabelFontSize
                color: Tokens.calculatorDisplayText
            }
            TapHandler { id: unitTap; onTapped: unitMenu.openAt(unitButton, line.row) }
        }
    }
    Row_ { row: 0 }
    Row_ { row: 1; y: Tokens.calculatorConvertRow }
    Item {
        objectName: "swapUnits"
        anchors.verticalCenter: parent.verticalCenter
        width: Tokens.calculatorConvertSwap; height: width
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Swap units")
        Accessible.onPressAction: rows.converter.swap()
        Rectangle { anchors.fill: parent; radius: height / 2; color: swapTap.pressed ? Tokens.calculatorKeyPressed : Tokens.calculatorToolButton }
        SFSymbol { anchors.centerIn: parent; name: "arrow.up.arrow.down"; pointSize: Tokens.calculatorWordFontSize; color: Tokens.calculatorToolGlyph }
        TapHandler { id: swapTap; onTapped: rows.converter.swap() }
    }
    UnitMenu {
        id: unitMenu
        converter: rows.converter
        transientParent: rows.Window.window
        onPicked: (row, unit) => rows.converter.setUnit(row, unit)
    }
}
