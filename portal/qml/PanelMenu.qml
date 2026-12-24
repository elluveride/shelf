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
        Repeater {
            model: menu.items
            Item {
                id: row
                required property var modelData
                readonly property bool sep: !!modelData.separator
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
                    visible: !row.sep && hover.hovered
                    anchors.fill: parent
                    radius: Tokens.filePanelMenuRadius - Tokens.filePanelMenuPadding
                    color: Tokens.accent
                }
                SFSymbol {
                    visible: !row.sep && !!row.modelData.checked
                    x: 6; anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"; pointSize: 10
                    color: hover.hovered ? "white" : Tokens.labelPrimary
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
                    color: hover.hovered ? "white" : Tokens.accent
                }
                Text {
                    id: label
                    visible: !row.sep
                    x: row.modelData.icon || row.modelData.symbol ? 46 : 24
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.text || ""
                    font: Tokens.bodyFont
                    color: hover.hovered ? "white" : Tokens.labelPrimary
                }
                HoverHandler { id: hover; enabled: !row.sep }
                TapHandler {
                    enabled: !row.sep
                    onTapped: { menu.close(); menu.picked(row.modelData.value) }
                }
            }
        }
    }
}
