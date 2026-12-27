import QtQuick
import QtQuick.Window
import ShelfKit

// "“App” is not responding." in the style of Shelf's other alerts (polkit, network): the app's icon, what happened, and
// Wait / Force Quit. Return and Esc wait; losing unsaved work takes a click. `hung` is HungApp (src/hungapp.h).
Window {
    id: dlg
    required property var hung
    flags: Qt.Dialog | Qt.FramelessWindowHint
    color: "transparent"
    title: qsTr("Not Responding")
    width: Tokens.portalDialogWidth
    height: card.implicitHeight
    onClosing: hung.wait()
    Shortcut { sequences: ["Escape", "Return", "Enter", "Ctrl+."]; onActivated: dlg.hung.wait() }

    Rectangle {
        id: card
        anchors.fill: parent
        implicitHeight: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        WindowDragArea { window: dlg; anchors.fill: parent }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: Tokens.windowOutlineInnerHighlight
            border.color: Tokens.windowHighlight
        }
        Column {
            id: col
            x: Tokens.portalDialogPadding
            y: Tokens.portalDialogIconTop
            width: parent.width - 2 * Tokens.portalDialogPadding
            readonly property real inset: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            AppIcon { x: col.inset; name: dlg.hung.icon; size: Tokens.portalDialogIconSize }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                x: col.inset; width: parent.width - 2 * x
                text: qsTr("“%1” is not responding.").arg(dlg.hung.name)
                textFormat: Text.PlainText
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap }
            Text {
                x: col.inset; width: parent.width - 2 * x
                text: qsTr("You can wait for it to respond, or force it to quit. If you force it to quit, you will lose any unsaved changes.")
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: [{ label: qsTr("Force Quit"), quit: true }, { label: qsTr("Wait"), quit: false }]
                    Rectangle {
                        required property var modelData
                        objectName: modelData.quit ? "forceQuit" : "wait"
                        width: (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: modelData.quit ? (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                                              : !Window.active ? Tokens.portalDialogButton : tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent
                        Text {
                            anchors.centerIn: parent
                            text: parent.modelData.label
                            font: Tokens.bodyFont
                            color: parent.modelData.quit || !Window.active ? Tokens.labelPrimary : "white"
                        }
                        TapHandler { id: tap; onTapped: parent.modelData.quit ? dlg.hung.forceQuit() : dlg.hung.wait() }
                    }
                }
            }
        }
    }
}
