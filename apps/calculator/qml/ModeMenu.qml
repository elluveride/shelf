import QtQuick
import QtQuick.Window
import ShelfKit

// The mode menu under the calculator button (Basic / Scientific / Programmer). Only Basic is implemented; the
// others are shown disabled, as a menu item list in the Golden Gate menu style (tokens menu.*).
Window {
    id: menu
    property string mode: "basic"
    flags: Qt.Popup | Qt.FramelessWindowHint
    color: "transparent"
    width: Tokens.calculatorMenuWidth
    height: 2 * Tokens.menuPadding + rows.length * Tokens.menuItemHeight
    readonly property var rows: [
        { id: "basic", text: qsTr("Basic"), enabled: true },
        { id: "scientific", text: qsTr("Scientific"), enabled: false },
        { id: "programmer", text: qsTr("Programmer"), enabled: false }
    ]

    function openAt(item) {
        const p = item.mapToGlobal(item.width / 2, item.height)
        x = p.x - width / 2 + Tokens.menuPadding * 4
        y = p.y + Tokens.menuPadding
        show()
        requestActivate()
    }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.menuRadius
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
        Column {
            y: Tokens.menuPadding
            width: parent.width
            Repeater {
                model: menu.rows
                delegate: Item {
                    required property var modelData
                    width: parent.width
                    height: Tokens.menuItemHeight
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.menuHighlightInset
                        anchors.rightMargin: Tokens.menuHighlightInset
                        radius: Tokens.menuHighlightRadius
                        color: Tokens.accent
                        visible: hov.hovered && modelData.enabled
                    }
                    Text {
                        x: Tokens.menuTextLeft - Tokens.menuPadding
                        anchors.verticalCenter: parent.verticalCenter
                        visible: menu.mode === modelData.id
                        text: "\u2713"
                        font: Tokens.bodyFont
                        color: Tokens.labelPrimary
                    }
                    Text {
                        x: Tokens.menuTextLeft + Tokens.menuCheckColumn
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.text
                        font: Tokens.bodyFont
                        color: !modelData.enabled ? Tokens.labelTertiary : hov.hovered ? "white" : Tokens.labelPrimary
                    }
                    HoverHandler { id: hov }
                    TapHandler {
                        enabled: modelData.enabled
                        onTapped: { menu.mode = modelData.id; menu.close() }
                    }
                }
            }
        }
    }
}
