import QtQuick
import ShelfKit

// The store's question before packages change (store.question), over the window: what else will be updated or removed.
// Measures of a Golden Gate alert (portalDialog tokens). Return takes the action unless it removes something; Esc cancels.
Item {
    id: root
    readonly property var q: store.question
    readonly property bool open: !!q.id
    property var shown: ({})        // keeps its text while it fades out
    onOpenChanged: if (open) { shown = q; card.forceActiveFocus() }
    visible: opacity > 0
    opacity: open ? 1 : 0
    Behavior on opacity { MotionAnimation { role: "appear" } }

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel => wheel.accepted = true }   // the window waits
    Rectangle { anchors.fill: parent; radius: Tokens.windowRadius; color: "black"; opacity: Tokens.appStoreQuestionDim }

    Rectangle {
        id: card
        objectName: "questionSheet"
        anchors.centerIn: parent
        width: Tokens.portalDialogWidth
        height: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: Tokens.appStoreHairline
        border.color: Tokens.portalDialogStroke
        Keys.onEscapePressed: store.answer(false)
        Keys.onReturnPressed: if (root.open && !root.shown.destructive) store.answer(true)
        Keys.onEnterPressed: if (root.open && !root.shown.destructive) store.answer(true)
        Accessible.role: Accessible.AlertMessage
        Accessible.name: root.shown.title || ""

        Column {
            id: col
            readonly property real inset: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            x: Tokens.portalDialogPadding
            y: Tokens.portalDialogIconTop
            width: parent.width - 2 * x
            AppIconImage {
                x: col.inset
                appId: root.shown.icon ? root.shown.id : "org.shelf.appstore"
                source: root.shown.icon || ""
                size: Tokens.portalDialogIconSize
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                x: col.inset
                width: col.width - 2 * x
                text: root.shown.title || ""
                textFormat: Text.PlainText
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap }
            Text {
                x: col.inset
                width: col.width - 2 * x
                text: root.shown.info || ""
                textFormat: Text.PlainText
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: [false, true]
                    Rectangle {
                        id: button
                        required property bool modelData
                        readonly property bool lit: modelData && !root.shown.destructive
                        objectName: modelData ? "questionYes" : "questionNo"
                        width: (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
                                   : (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                        Accessible.role: Accessible.Button
                        Accessible.name: label.text
                        Accessible.onPressAction: store.answer(modelData)
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: button.modelData ? (root.shown.action || "") : qsTr("Cancel")
                            font: Tokens.bodyFont
                            color: button.lit ? "white" : button.modelData ? Tokens.portalDialogError : Tokens.labelPrimary
                        }
                        TapHandler { id: tap; enabled: root.open; onTapped: store.answer(button.modelData) }
                    }
                }
            }
        }
    }
}
