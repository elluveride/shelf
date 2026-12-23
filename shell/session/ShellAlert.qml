import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// An alert of the shell itself (Alerts: the desktop's files, uninstalling an app): Golden Gate layout from the
// portalDialog tokens like SessionDialog and Finder's JobAlert. Two buttons side by side with the default on the right,
// one or three and more full width with the default on top. Return = default, Esc = cancel.
Window {
    id: dlg
    property bool live: true   // OnDemand: complete and allowed to open
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-alert"
    visible: false
    readonly property var prompt: Alerts.current
    readonly property var buttons: live ? prompt.buttons || [] : []
    readonly property bool stacked: buttons.length !== 2
    readonly property var ordered: {
        const def = buttons.filter((b) => !!b["default"]), rest = buttons.filter((b) => !b["default"])
        return stacked ? def.concat(rest) : rest.concat(def)
    }
    property bool all: false

    Component.onCompleted: {
        LayerShell.configure(dlg, "shelf-session", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => dlg.buttons.length > 0)
    }
    onButtonsChanged: { all = false; if (buttons.length) { keys.forceActiveFocus(); Qt.callLater(syncBlur) } }
    function syncBlur() { LayerShell.setBlurRect(dlg, 0, 0, 1, 1) }   // opaque card, see SessionDialog
    function pressDefault() { for (const b of buttons) if (b["default"]) { Alerts.answer(b.id, all); return } }

    Rectangle { anchors.fill: parent; color: Tokens.portalDialogDim }
    MouseArea { anchors.fill: parent }   // modal
    Item {
        id: keys
        focus: true
        Keys.onEscapePressed: Alerts.cancel()
        Keys.onReturnPressed: dlg.pressDefault()
        Keys.onEnterPressed: dlg.pressDefault()
    }
    Rectangle {
        objectName: "shellAlert"
        width: Tokens.portalDialogWidth
        height: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.08
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        Rectangle {   // window rim
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: Tokens.windowOutlineInnerHighlight
            border.color: Tokens.windowHighlight
        }
        Column {
            id: col
            readonly property real inset: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            x: Tokens.portalDialogPadding
            y: Tokens.portalDialogIconTop
            width: parent.width - 2 * Tokens.portalDialogPadding
            AppIcon { x: col.inset; name: dlg.prompt.icon || "finder"; size: Tokens.portalDialogIconSize }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                objectName: "shellAlertTitle"
                x: col.inset
                width: col.width - 2 * col.inset
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 5; elide: Text.ElideRight
                text: dlg.prompt.title || ""
                textFormat: Text.PlainText
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap; visible: info.visible }
            Text {
                id: info
                visible: text !== ""
                x: col.inset
                width: col.width - 2 * col.inset
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 10; elide: Text.ElideRight
                text: dlg.prompt.info || ""
                textFormat: Text.PlainText
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap; visible: allRow.visible }
            Item {
                id: allRow
                visible: !!dlg.prompt.applyToAll
                x: col.inset
                width: col.width - 2 * col.inset
                height: Math.max(box.height, label.implicitHeight)
                Rectangle {
                    id: box
                    anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.settingsCheckBox; height: width
                    radius: Tokens.settingsCheckBoxRadius
                    color: dlg.all ? Tokens.accent : Tokens.portalDialogButton
                    border.width: dlg.all ? 0 : 1
                    border.color: Tokens.portalDialogStroke
                    SFSymbol {
                        visible: dlg.all
                        anchors.centerIn: parent
                        name: "checkmark"; pointSize: Tokens.settingsCheckBox * 0.65
                        color: "white"
                    }
                }
                Text {
                    id: label
                    x: box.width + Tokens.portalDialogBodyGap
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Apply to All"
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                }
                TapHandler { onTapped: dlg.all = !dlg.all }
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Flow {
                width: col.width
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: dlg.ordered
                    Rectangle {
                        id: button
                        required property var modelData
                        readonly property bool lit: !!modelData["default"]
                        objectName: "shellAlertButton-" + modelData.id
                        width: dlg.stacked ? col.width : (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
                                   : (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                        Text {
                            anchors.centerIn: parent
                            text: button.modelData.text
                            font: Tokens.bodyFont
                            color: button.lit ? "white" : button.modelData.destructive ? Tokens.portalDialogError : Tokens.labelPrimary
                        }
                        TapHandler { id: tap; onTapped: Alerts.answer(button.modelData.id, dlg.all) }
                    }
                }
            }
        }
    }
}
