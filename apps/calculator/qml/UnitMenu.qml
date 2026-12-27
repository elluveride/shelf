import QtQuick
import QtQuick.Window
import ShelfKit

// The units of Convert: the categories on the left, the units of the one under the pointer on the right.
// By keyboard: up and down, left and right between the lists, the beginning of a name, Return, Escape.
Window {
    id: menu
    required property var converter
    property int row: 0               // which of the two units is chosen
    property string category
    property var units: []
    property int unitRow: -1
    property bool inUnits: true       // which list the keyboard is in
    property string typed
    signal picked(int row, string unit)
    flags: Qt.Popup | Qt.FramelessWindowHint
    color: "transparent"
    readonly property var categories: converter.categories
    readonly property int categoryRow: categories.findIndex((c) => c.id === category)
    width: Tokens.calculatorUnitMenuCategories + Tokens.calculatorUnitMenuUnits
    height: 2 * Tokens.menuPadding + categories.length * Tokens.menuItemHeight

    function show_(c) {
        category = c
        units = converter.units(c)
        unitRow = units.findIndex((u) => u.id === (row === 0 ? converter.from : converter.to))
    }
    function openAt(item, which) {
        row = which
        show_(converter.category)
        inUnits = true
        typed = ""
        const p = item.mapToGlobal(0, item.height)
        x = p.x
        y = p.y + Tokens.menuPadding
        show()
        requestActivate()
        unitList.at = unitRow
        unitList.reveal(Math.max(0, unitRow))
    }
    function choose(i) {
        if (i < 0 || i >= units.length) return
        const id = units[i].id
        menu.close()
        menu.picked(row, id)
    }
    function step(by) {
        if (inUnits) unitRow = Math.max(0, Math.min(units.length - 1, unitRow + by))
        else show_(categories[Math.max(0, Math.min(categories.length - 1, categoryRow + by))].id)
    }
    onUnitRowChanged: unitList.at = unitRow
    Timer { id: forget; interval: 1000; onTriggered: menu.typed = "" }
    Connections {   // rates that arrive while the list is open can bring or take a currency
        target: menu.converter
        enabled: menu.visible && menu.category === "currency"
        function onChanged() { const id = menu.unitRow >= 0 ? menu.units[menu.unitRow].id : ""; menu.units = menu.converter.units("currency"); menu.unitRow = menu.units.findIndex((u) => u.id === id) }
    }

    component Line: Item {
        id: line
        property string text
        property string note
        property bool lit: false
        property bool strong: false    // the list the keyboard is in
        property bool checked: false
        signal chosen()
        signal entered()
        width: ListView.view ? ListView.view.width : parent.width
        height: Tokens.menuItemHeight
        Accessible.role: Accessible.MenuItem
        Accessible.name: note ? text + ", " + note : text
        Accessible.checkable: true
        Accessible.checked: checked
        Accessible.focused: lit && strong
        Accessible.onPressAction: chosen()
        Rectangle {
            anchors { fill: parent; leftMargin: Tokens.menuHighlightInset; rightMargin: Tokens.menuHighlightInset }
            radius: Tokens.menuHighlightRadius
            color: line.strong ? Tokens.accent : Tokens.calculatorKeyPressed
            visible: line.lit
        }
        Text {
            id: noteText
            anchors { right: parent.right; rightMargin: Tokens.menuTextLeft; verticalCenter: parent.verticalCenter }
            text: line.note
            font: Tokens.bodyFont
            color: line.lit && line.strong ? "white" : Tokens.labelSecondary
        }
        Text {
            anchors { left: parent.left; leftMargin: Tokens.menuTextLeft; right: noteText.left; rightMargin: Tokens.menuPadding; verticalCenter: parent.verticalCenter }
            text: line.text
            elide: Text.ElideRight
            font: Tokens.bodyFont
            color: line.lit && line.strong ? "white" : Tokens.labelPrimary
        }
        HoverHandler { onHoveredChanged: if (hovered) line.entered() }
        TapHandler { onTapped: line.chosen() }
    }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.menuRadius
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
        focus: true
        Accessible.role: Accessible.PopupMenu
        Accessible.name: qsTr("Units")
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Down) menu.step(1)
            else if (e.key === Qt.Key_Up) menu.step(-1)
            else if (e.key === Qt.Key_Left) menu.inUnits = false
            else if (e.key === Qt.Key_Right || e.key === Qt.Key_Tab) { menu.inUnits = true; if (menu.unitRow < 0) menu.unitRow = 0 }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                if (menu.inUnits) unitList.choose(menu.unitRow)
                else { menu.inUnits = true; if (menu.unitRow < 0) menu.unitRow = 0 }
            } else if (e.key === Qt.Key_Escape) menu.close()
            else if (e.text.length === 1 && e.text > " ") {
                menu.typed += e.text.toLowerCase()
                forget.restart()
                const list = menu.inUnits ? menu.units : menu.categories
                const i = list.findIndex((u) => u.name.toLowerCase().startsWith(menu.typed) || (u.symbol || "").toLowerCase() === menu.typed)
                if (i >= 0) { if (menu.inUnits) menu.unitRow = i; else menu.show_(list[i].id) }
            } else return
            e.accepted = true
        }
        Column {
            y: Tokens.menuPadding
            width: Tokens.calculatorUnitMenuCategories
            Repeater {
                model: menu.categories
                Line {
                    required property var modelData
                    required property int index
                    text: modelData.name
                    lit: menu.category === modelData.id
                    strong: !menu.inUnits
                    onEntered: { menu.inUnits = false; if (menu.category !== modelData.id) menu.show_(modelData.id) }
                    onChosen: menu.show_(modelData.id)
                }
            }
        }
        Rectangle {
            x: Tokens.calculatorUnitMenuCategories; y: Tokens.menuPadding
            width: 1; height: parent.height - 2 * y
            color: Tokens.settingsMenuStroke
        }
        MenuList {
            id: unitList
            objectName: "units"
            x: Tokens.calculatorUnitMenuCategories + Tokens.menuHighlightInset; y: Tokens.menuPadding
            fixedWidth: Tokens.calculatorUnitMenuUnits - 2 * Tokens.menuHighlightInset
            width: fixedWidth; height: implicitHeight
            maxHeight: parent.height - 2 * y
            rowHeight: Tokens.menuItemHeight; rowRadius: Tokens.menuHighlightRadius
            textLeft: Tokens.menuTextLeft - Tokens.menuHighlightInset
            open: menu.visible
            strong: menu.inUnits
            keep: true
            items: menu.units.map((u) => ({ text: u.name, note: u.symbol }))
            onPointed: (i) => { if (i >= 0) { menu.inUnits = true; menu.unitRow = i } }
            onPicked: (i) => menu.choose(i)
        }
    }
}
