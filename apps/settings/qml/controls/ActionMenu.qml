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
        color: tap.pressed || menu.opened ? Tokens.settingsControl : "transparent"
        border.width: 1
        border.color: Tokens.labelSecondary
        SFSymbol { anchors.centerIn: parent; name: "ellipsis"; pointSize: Tokens.settingsWifiMenuGlyph; color: Tokens.labelSecondary }
    }
    FocusRing { target: am }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; id: tap; onTapped: am.popup() }
    B.Popup {
        id: menu
        objectName: "actionMenu"
        focus: true   // Escape closes the menu, not the sheet it is on
        modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
        padding: 5
        enter: MenuEnter {}
        property bool chosen: false
        readonly property MenuBlink blink: MenuBlink {}
        property int at: -1        // the entry the keyboard or the pointer is on
        function pick(i) {
            if (i < 0 || i >= am.actions.length) return
            const v = am.actions[i].value
            blink.choose(() => { menu.chosen = true; menu.close(); am.activated(v) })
        }
        function step(by) { at = Math.max(0, Math.min(am.actions.length - 1, at < 0 ? (by > 0 ? 0 : am.actions.length - 1) : at + by)) }
        onAboutToShow: { chosen = false; at = -1; blink.ready() }
        onAboutToHide: blink.stop()
        exit: MenuExit { chosen: menu.chosen }
        x: am.width - width
        y: am.height + 2
        background: Rectangle {
            radius: Tokens.menuRadius
            color: Tokens.settingsMenu
            border.width: 1
            border.color: Tokens.settingsMenuStroke
        }
        contentItem: Column {
            id: entries
            focus: true
            Keys.onUpPressed: menu.step(-1)
            Keys.onDownPressed: menu.step(1)
            Keys.onSpacePressed: menu.pick(menu.at)
            Keys.onReturnPressed: menu.pick(menu.at)
            Keys.onEnterPressed: menu.pick(menu.at)
            property real widest: 0   // the highlight spans the menu
            Repeater {
                model: am.actions
                Rectangle {
                    id: item
                    required property var modelData
                    required property int index
                    readonly property bool lit: menu.at === index && menu.blink.lit
                    width: Math.max(Tokens.settingsWifiMenuMinWidth, entries.widest + 24)
                    height: Tokens.settingsMenuItemHeight
                    radius: Tokens.menuRadius - 3
                    color: item.lit ? Tokens.accent : "transparent"
                    Text {
                        id: label
                        onImplicitWidthChanged: entries.widest = Math.max(entries.widest, implicitWidth)
                        x: 12; anchors.verticalCenter: parent.verticalCenter
                        text: item.modelData.text
                        font: Tokens.bodyFont
                        color: item.lit ? "white" : Tokens.labelPrimary
                    }
                    HoverHandler { onHoveredChanged: if (!menu.blink.running) { if (hovered) menu.at = item.index; else if (menu.at === item.index) menu.at = -1 } }
                    TapHandler { onTapped: { menu.at = item.index; menu.pick(item.index) } }
                }
            }
        }
    }
}
