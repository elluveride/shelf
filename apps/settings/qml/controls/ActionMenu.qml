import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit

// The round "…" button at the end of a list row (Wi-Fi networks): opens a menu of actions.
// actions: [{ value, text }]
Item {
    id: am
    property var actions: []
    signal activated(string value)
    signal aboutToOpen()   // remember what the row stood for: lists may reorder under an open menu
    function popup() { aboutToOpen(); menu.open() }
    implicitWidth: Tokens.settingsPopupButton
    implicitHeight: Tokens.settingsPopupButton
    width: implicitWidth; height: implicitHeight
    activeFocusOnTab: enabled
    Keys.onSpacePressed: am.popup()
    Rectangle {
        anchors.centerIn: parent
        width: Tokens.settingsWifiMenuButton; height: width; radius: width / 2
        color: menu.visible ? Tokens.settingsControl : "transparent"
        border.width: 1
        border.color: Tokens.labelSecondary
        SFSymbol { anchors.centerIn: parent; name: "ellipsis"; pointSize: Tokens.settingsWifiMenuGlyph; color: Tokens.labelSecondary }
    }
    FocusRing { target: am }
    MouseArea { anchors.fill: parent; enabled: am.enabled; onPressed: am.popup() }
    B.Popup {
        id: menu
        objectName: "actionMenu"
        focus: true   // Escape closes the menu, not the sheet it is on
        modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
        padding: 5
        enter: MenuEnter {}
        property bool chosen: false
        onAboutToShow: { chosen = false; list.at = -1 }
        exit: MenuExit { chosen: menu.chosen }
        margins: Tokens.settingsMenuMargin
        x: am.width - width
        y: am.height + 2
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
            textLeft: 12
            minWidth: Tokens.settingsWifiMenuMinWidth
            maxHeight: (am.Window.window ? am.Window.window.height : 10000) - 2 * (menu.margins + menu.padding)
            items: am.actions
            onPicked: (i) => { const v = am.actions[i].value; menu.chosen = true; menu.close(); am.activated(v) }
            onDroppedOutside: menu.close()
        }
    }
}
