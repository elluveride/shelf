import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit

// Value text + round up/down chevron button; opens a menu with the current choice checked.
// options: [{ value, text }]. Disabled popups show their (fixed) value dimmed.
Item {
    id: pb
    property var options: []
    property var value
    property string text: {
        for (let i = 0; i < options.length; ++i)
            if (options[i].value === value)
                return options[i].text
        return value === undefined ? "" : String(value)
    }
    property color swatch: "transparent"
    property real maxTextWidth: Tokens.settingsPopupTextMax   // a longer choice ends in an ellipsis; the menu shows it whole
    signal activated(var value)
    property bool ownMenu: false       // the button only: opening() asks for another menu (FontButton)
    signal opening(bool byKey)
    implicitWidth: row.implicitWidth + Tokens.settingsPopupInset
    implicitHeight: Tokens.settingsPopupButton
    width: implicitWidth; height: implicitHeight
    activeFocusOnTab: enabled && (ownMenu || options.length > 0)
    function openByKey() { if (ownMenu) { opening(true); return } menu.byKey = true; menu.open() }
    Keys.onSpacePressed: openByKey()
    Keys.onUpPressed: openByKey()
    Keys.onDownPressed: openByKey()
    FocusRing { target: pb }

    Row {
        id: row
        spacing: 8
        height: parent.height
        Rectangle {
            visible: pb.swatch.a > 0
            width: Tokens.settingsPopupSwatch; height: width; radius: width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: pb.swatch
            border.width: 1; border.color: Tokens.separator   // white on a white row
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, pb.maxTextWidth + rightPadding)
            elide: Text.ElideRight
            text: pb.text
            font: Tokens.settingsLabelFont
            color: Tokens.labelPrimary
            rightPadding: Tokens.settingsPopupGap - row.spacing
        }
        Rectangle {
            width: Tokens.settingsPopupButton; height: width; radius: width / 2
            color: Tokens.settingsControl
            SFSymbol {
                anchors.centerIn: parent
                name: "chevron.up.chevron.down"; pointSize: 9; color: Tokens.labelPrimary
            }
        }
    }
    MouseArea {   // a menu opens on the press; dragging into it and letting go chooses (MenuList)
        anchors.fill: parent
        enabled: pb.enabled && (pb.ownMenu || pb.options.length > 0)
        onPressed: if (pb.ownMenu) pb.opening(false); else menu.open()
    }
    B.Popup {
        id: menu
        padding: 5
        focus: true   // Escape closes the menu, not the sheet it is on
        modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
        enter: MenuEnter {}
        property bool chosen: false
        property bool byKey: false
        exit: MenuExit { chosen: menu.chosen }
        x: -8
        margins: Tokens.settingsMenuMargin
        // The current item lies over the button. Inside the window; what doesn't fit scrolls (Login Items' Add... lists every
        // app), and then too the current item stays over the button as far as the list goes.
        onAboutToShow: {
            chosen = false
            const current = pb.options.findIndex((o) => o.value === pb.value), i = Math.max(0, current)
            const top = pb.mapToItem(null, 0, 0).y, all = pb.options.length * Tokens.settingsMenuItemHeight + 2 * padding
            const h = Math.min(all, list.maxHeight + 2 * padding)
            const over = top + (pb.height - Tokens.settingsMenuItemHeight) / 2 - padding - i * Tokens.settingsMenuItemHeight
            const real_ = Math.max(margins, Math.min(over, (pb.Window.window ? pb.Window.window.height : 10000) - margins - h))
            y = real_ - top
            list.scrollTo(real_ - over)
            list.at = byKey ? current : -1   // opened with the keyboard: it starts at the current one
            byKey = false
        }
        background: Rectangle {
            radius: Tokens.menuRadius
            color: Tokens.settingsMenu
            border.width: 1
            border.color: Tokens.settingsMenuStroke
        }
        contentItem: MenuList {
            id: list
            focus: true
            open: menu.visible
            minWidth: pb.width + 16
            maxHeight: (pb.Window.window ? pb.Window.window.height : 10000) - 2 * (menu.margins + menu.padding)
            items: pb.options.map((o) => ({ text: o.text, checked: o.value === pb.value }))
            onPicked: (i) => { const v = pb.options[i].value; menu.chosen = true; menu.close(); if (v !== pb.value) pb.activated(v) }
            onDroppedOutside: menu.close()
        }
    }
}
