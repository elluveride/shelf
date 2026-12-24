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
        modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
        padding: 5
        enter: MenuEnter {}
        property bool chosen: false
        readonly property MenuBlink blink: MenuBlink {}
        onAboutToShow: { chosen = false; blink.ready() }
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
            property real widest: 0   // the highlight spans the menu
            Repeater {
                model: am.actions
                Rectangle {
                    id: item
                    required property var modelData
                    width: Math.max(Tokens.settingsWifiMenuMinWidth, entries.widest + 24)
                    height: Tokens.settingsMenuItemHeight
                    radius: Tokens.menuRadius - 3
                    color: hover.hovered && menu.blink.lit ? Tokens.accent : "transparent"
                    Text {
                        id: label
                        onImplicitWidthChanged: entries.widest = Math.max(entries.widest, implicitWidth)
                        x: 12; anchors.verticalCenter: parent.verticalCenter
                        text: item.modelData.text
                        font: Tokens.bodyFont
                        color: hover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                    }
                    HoverHandler { id: hover }
                    TapHandler {
                        onTapped: {
                            const v = item.modelData.value
                            menu.blink.choose(() => { menu.chosen = true; menu.close(); am.activated(v) })
                        }
                    }
                }
            }
        }
    }
}
