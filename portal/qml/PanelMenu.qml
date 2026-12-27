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
    exit: MenuExit { chosen: menu.chosen }
    property bool chosen: false
    margins: Tokens.settingsMenuMargin
    onAboutToShow: { chosen = false; list.at = -1 }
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
    contentItem: MenuList {
        id: list
        focus: true
        open: menu.visible
        rowHeight: Tokens.filePanelMenuItemHeight
        rowRadius: Tokens.filePanelMenuRadius - Tokens.filePanelMenuPadding
        minWidth: Math.max(menu.control ? menu.control.width : 0, Tokens.filePanelMenuMinWidth)
        maxHeight: (menu.control && menu.control.Window.window ? menu.control.Window.window.height : 10000) - 2 * (menu.margins + menu.padding)
        items: menu.items.map((it) => ({ text: it.text, sep: !!it.separator, checked: it.checked, icon: it.icon, symbol: it.symbol }))
        onPicked: (i) => { const v = menu.items[i].value; menu.chosen = true; menu.close(); menu.picked(v) }
        onDroppedOutside: menu.close()
    }
}
