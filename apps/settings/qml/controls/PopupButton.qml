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
    signal activated(var value)
    implicitWidth: row.implicitWidth
    implicitHeight: Tokens.settingsPopupButton
    width: implicitWidth; height: implicitHeight

    Row {
        id: row
        spacing: 8
        height: parent.height
        Rectangle {
            visible: pb.swatch.a > 0
            width: 14; height: 14; radius: 7
            anchors.verticalCenter: parent.verticalCenter
            color: pb.swatch
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: pb.text
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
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
    TapHandler {
        gesturePolicy: TapHandler.ReleaseWithinBounds
        enabled: pb.enabled && pb.options.length > 0
        onTapped: menu.open()
    }
    B.Popup {
        id: menu
        padding: 5
        modal: true; dim: false   // a click on an entry must not also press the row under the menu (its TapHandler hears every press)
        enter: MenuEnter {}
        property bool chosen: false
        readonly property MenuBlink blink: MenuBlink {}
        onAboutToShow: { chosen = false; blink.ready() }
        onAboutToHide: blink.stop()
        exit: MenuExit { chosen: menu.chosen }
        x: -8
        y: {
            let i = 0
            for (let k = 0; k < pb.options.length; ++k)
                if (pb.options[k].value === pb.value) i = k
            return (pb.height - Tokens.settingsMenuItemHeight) / 2 - padding - i * Tokens.settingsMenuItemHeight
        }
        background: Rectangle {
            radius: Tokens.menuRadius
            color: Tokens.settingsMenu
            border.width: 1
            border.color: Tokens.settingsMenuStroke
        }
        // inside the window; what doesn't fit scrolls (Login Items' Add... lists every app)
        margins: Tokens.settingsMenuMargin
        readonly property real roomy: (pb.Window.window ? pb.Window.window.height : 10000) - 2 * (margins + padding)
        onOpened: {
            const i = pb.options.findIndex((o) => o.value === pb.value)
            view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, (i + 0.5) * Tokens.settingsMenuItemHeight - view.height / 2))
        }
        contentItem: Flickable {
            id: view
            implicitWidth: entries.width; implicitHeight: Math.min(entries.height, menu.roomy)
            contentWidth: entries.width; contentHeight: entries.height
            interactive: contentHeight > height
            clip: interactive
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: entries
                property real widest: 0   // the highlight spans the menu
                Repeater {
                    model: pb.options
                    Rectangle {
                        id: item
                        required property var modelData
                        width: Math.max(pb.width + 16, entries.widest + 40)
                        height: Tokens.settingsMenuItemHeight
                        radius: Tokens.menuRadius - 3
                        color: hover.hovered && menu.blink.lit ? Tokens.accent : "transparent"
                        SFSymbol {
                            visible: item.modelData.value === pb.value
                            x: 6; anchors.verticalCenter: parent.verticalCenter
                            name: "checkmark"; pointSize: 10
                            color: hover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                        }
                        Text {
                            id: label
                            onImplicitWidthChanged: entries.widest = Math.max(entries.widest, implicitWidth)
                            x: 24; anchors.verticalCenter: parent.verticalCenter
                            text: item.modelData.text
                            font: Tokens.bodyFont
                            color: hover.hovered && menu.blink.lit ? "white" : Tokens.labelPrimary
                        }
                        HoverHandler { id: hover }
                        TapHandler {
                            onTapped: {
                                const v = item.modelData.value
                                menu.blink.choose(() => { menu.chosen = true; menu.close(); if (v !== pb.value) pb.activated(v) })
                            }
                        }
                    }
                }
            }
        }
    }
}
