import QtQuick
import QtQuick.Window
import ShelfKit

// The mode menu under the calculator button (27-Golden-Gate-Calculator.png): the modes with their glyphs, then Convert as a
// switch of its own. Math Notes and RPN Mode, which macOS lists too, aren't there: Shelf has neither.
// Also by keyboard: arrows, Return or Space, Escape.
Window {
    id: menu
    property string mode: "basic"
    property bool converting: false
    property int row: -1
    signal picked(string mode)
    signal convertToggled()
    flags: Qt.Popup | Qt.FramelessWindowHint
    color: "transparent"
    width: Tokens.calculatorMenuWidth
    height: 2 * Tokens.menuPadding + (rows.length - 1) * Tokens.menuItemHeight + Tokens.menuSeparatorHeight
    readonly property var rows: [
        { id: "basic", text: qsTr("Basic"), key: "\u23181", glyph: "plus.minus.multiply.divide" },
        { id: "scientific", text: qsTr("Scientific"), key: "\u23182", glyph: "function" },
        { id: "programmer", text: qsTr("Programmer"), key: "\u23183", glyph: "cpu" },
        { id: "" },
        { id: "convert", text: qsTr("Convert"), key: "" }
    ]
    function works(i) { return i >= 0 && i < rows.length && rows[i].id !== "" && (rows[i].id !== "convert" || mode !== "programmer") }
    function step(by) {
        let i = row < 0 ? (by > 0 ? -1 : rows.length) : row
        do i += by; while (i >= 0 && i < rows.length && !works(i))
        if (works(i)) row = i
    }
    function choose(i) {
        if (!works(i)) return
        const id = rows[i].id
        menu.close()
        if (id === "convert") menu.convertToggled()
        else menu.picked(id)
    }

    function openAt(item) {
        const p = item.mapToGlobal(item.width / 2, item.height)
        x = p.x - width / 2 + Tokens.menuPadding * 4
        y = p.y + Tokens.menuPadding
        row = -1
        show()
        requestActivate()
    }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.menuRadius
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
        focus: true
        Accessible.role: Accessible.PopupMenu
        Accessible.name: qsTr("Mode")
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Down) menu.step(1)
            else if (e.key === Qt.Key_Up) menu.step(-1)
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) menu.choose(menu.row)
            else if (e.key === Qt.Key_Escape) menu.close()
            else return
            e.accepted = true
        }
        Column {
            y: Tokens.menuPadding
            width: parent.width
            Repeater {
                model: menu.rows
                delegate: Item {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property bool lit: menu.row === index
                    readonly property bool on: modelData.id === "convert" ? menu.converting : menu.mode === modelData.id
                    width: parent.width
                    height: modelData.id === "" ? Tokens.menuSeparatorHeight : Tokens.menuItemHeight
                    Accessible.ignored: modelData.id === ""
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.text || ""
                    Accessible.checkable: true
                    Accessible.checked: on
                    Accessible.focused: lit
                    Accessible.onPressAction: menu.choose(index)
                    Rectangle {
                        visible: line.modelData.id === ""
                        anchors.verticalCenter: parent.verticalCenter
                        x: Tokens.menuSeparatorInset; width: parent.width - 2 * x; height: 1
                        color: Tokens.settingsMenuStroke
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.menuHighlightInset
                        anchors.rightMargin: Tokens.menuHighlightInset
                        radius: Tokens.menuHighlightRadius
                        color: Tokens.accent
                        visible: line.lit
                    }
                    Text {
                        x: Tokens.menuTextLeft - Tokens.menuPadding
                        anchors.verticalCenter: parent.verticalCenter
                        visible: line.on && line.modelData.id !== ""
                        text: "\u2713"
                        font: Tokens.bodyFont
                        color: line.lit ? "white" : Tokens.labelPrimary
                    }
                    SFSymbol {
                        visible: !!line.modelData.glyph
                        x: Tokens.menuTextLeft + Tokens.menuCheckColumn
                        anchors.verticalCenter: parent.verticalCenter
                        name: line.modelData.glyph || ""
                        pointSize: Tokens.menuGlyphSize
                        color: line.lit ? "white" : Tokens.labelPrimary
                    }
                    Text {
                        x: Tokens.menuTextLeft + Tokens.menuCheckColumn + (line.modelData.glyph ? Tokens.menuGlyphSize + Tokens.menuGlyphGap : 0)
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.modelData.text || ""
                        font: Tokens.bodyFont
                        color: line.lit ? "white" : menu.works(line.index) ? Tokens.labelPrimary : Tokens.labelTertiary
                    }
                    Text {
                        anchors { right: parent.right; rightMargin: Tokens.menuTextLeft; verticalCenter: parent.verticalCenter }
                        text: line.modelData.key || ""
                        font: Tokens.symbolFont
                        color: line.lit ? "white" : Tokens.labelSecondary
                    }
                    HoverHandler { onHoveredChanged: if (hovered) menu.row = menu.works(line.index) ? line.index : -1; else if (menu.row === line.index) menu.row = -1 }
                    TapHandler { onTapped: menu.choose(line.index) }
                }
            }
        }
    }
}
