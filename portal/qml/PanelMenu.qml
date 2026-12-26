import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit

// A pop-up menu for panels (view, path, filters, choices). items: [{ text, value, symbol, icon, checked, separator }].
// Opens with the checked item over the control like macOS pop-up buttons (aligned: true), or below it.
B.Popup {
    id: menu
    property var items: []
    property bool aligned: false
    property Item control
    signal picked(var value)
    padding: Tokens.filePanelMenuPadding
    modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
    focus: true
    closePolicy: B.Popup.CloseOnEscape | B.Popup.CloseOnPressOutside
    enter: MenuEnter {}
    exit: MenuExit {}
    property int at: -1   // the row the pointer or the keyboard is on
    onAboutToShow: at = -1
    function step(by) {
        let i = at < 0 ? (aligned ? checkedIndex() : by > 0 ? 0 : items.length - 1) : at + by
        while (i >= 0 && i < items.length && items[i].separator) i += by
        if (i >= 0 && i < items.length) at = i
    }
    function choose(i) {
        if (i < 0 || i >= items.length || items[i].separator) return
        const v = items[i].value
        close()
        picked(v)
    }
    function checkedIndex() {
        for (let i = 0; i < items.length; ++i)
            if (items[i].checked) return i
        return 0
    }
    function popupFor(c) {
        control = c
        x = 0
        y = aligned ? (c.height - Tokens.filePanelMenuItemHeight) / 2 - padding - checkedIndex() * Tokens.filePanelMenuItemHeight
                    : c.height + 4
        open()
    }
    background: Rectangle {
        radius: Tokens.filePanelMenuRadius
        color: Tokens.filePanelMenu
        border.width: 1
        border.color: Tokens.filePanelMenuStroke
    }
    contentItem: Column {
        focus: true
        Accessible.role: Accessible.PopupMenu
        Keys.onUpPressed: menu.step(-1)
        Keys.onDownPressed: menu.step(1)
        Keys.onSpacePressed: menu.choose(menu.at)
        Keys.onReturnPressed: menu.choose(menu.at)
        Keys.onEnterPressed: menu.choose(menu.at)
        Repeater {
            model: menu.items
            Item {
                id: row
                required property var modelData
                required property int index
                readonly property bool sep: !!modelData.separator
                readonly property bool lit: menu.at === index && !sep
                Accessible.ignored: sep
                Accessible.role: Accessible.MenuItem
                Accessible.name: modelData.text || ""
                Accessible.checked: !!modelData.checked
                Accessible.focused: lit
                width: Math.max(menu.control ? menu.control.width : 0, Tokens.filePanelMenuMinWidth,
                                label.implicitWidth + label.x + 16)
                height: sep ? 9 : Tokens.filePanelMenuItemHeight
                Rectangle {
                    visible: row.sep
                    anchors.centerIn: parent
                    width: parent.width - 18; height: 1
                    color: Tokens.filePanelSeparator
                }
                Rectangle {
                    visible: row.lit
                    anchors.fill: parent
                    radius: Tokens.filePanelMenuRadius - Tokens.filePanelMenuPadding
                    color: Tokens.accent
                }
                SFSymbol {
                    visible: !row.sep && !!row.modelData.checked
                    x: 6; anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"; pointSize: 10
                    color: row.lit ? "white" : Tokens.labelPrimary
                }
                Image {
                    id: icon
                    visible: !row.sep && !!row.modelData.icon
                    x: 24; anchors.verticalCenter: parent.verticalCenter
                    width: 16; height: 16
                    sourceSize: Qt.size(32, 32)
                    source: row.modelData.icon || ""
                }
                SFSymbol {
                    visible: !row.sep && !row.modelData.icon && !!row.modelData.symbol
                    x: 24; anchors.verticalCenter: parent.verticalCenter
                    name: row.modelData.symbol || ""; pointSize: 12
                    color: row.lit ? "white" : Tokens.accent
                }
                Text {
                    id: label
                    visible: !row.sep
                    x: row.modelData.icon || row.modelData.symbol ? 46 : 24
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.text || ""
                    font: Tokens.bodyFont
                    color: row.lit ? "white" : Tokens.labelPrimary
                }
                HoverHandler { enabled: !row.sep; onHoveredChanged: if (hovered) menu.at = row.index; else if (menu.at === row.index) menu.at = -1 }
                TapHandler {
                    enabled: !row.sep
                    onTapped: menu.choose(row.index)
                }
            }
        }
    }
}
