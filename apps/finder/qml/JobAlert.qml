import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// A KIO job's question as a Golden Gate alert (FileOps.askUser, src/jobui.cpp): name conflicts ("An item named
// “X” already exists in this location." Keep Both / Stop / Replace), items that can't be copied (Skip / Stop),
// worker message boxes, untrusted certificates, delete confirmations. Layout = portalDialog tokens (measured on
// 27-Golden-Gate-Finder-Accessory-Permission.png): icon top-left, bold title, body, then the buttons: two side by
// side (default on the right), three or more stacked full-width with the default on top, as macOS 26+ alerts.
Window {
    id: alert
    required property var prompt     // { id, kind, title, info, icon, buttons: [{ id, text, default, cancel }], applyToAll }
    property bool applyToAll: false
    property bool answered: false
    readonly property var buttons: prompt.buttons || []
    readonly property bool stacked: buttons.length > 2
    readonly property var ordered: {
        // side by side: default last (right), unless the other one deletes: that is always right, red and not for Return;
        // stacked: default first
        const b = buttons.slice()
        const isDef = x => !!x["default"]
        if (!stacked && b.some(x => x.destructive)) return b.filter(x => !x.destructive).concat(b.filter(x => x.destructive))
        return stacked ? b.filter(isDef).concat(b.filter(x => !isDef(x)))
                       : b.filter(x => !isDef(x)).concat(b.filter(isDef))
    }
    width: Tokens.portalDialogWidth
    height: card.implicitHeight
    flags: Qt.Dialog | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    title: "Finder"
    x: (Screen.width - width) / 2
    y: (Screen.height - height) / 2 - Screen.height * 0.08

    function choose(id) {
        if (answered) return
        answered = true
        FileOps.answer(prompt.id, id, applyToAll)
        alert.close()
    }
    function cancelId() {
        for (const b of buttons) if (b.cancel) return b.id
        return buttons.length ? buttons[buttons.length - 1].id : "stop"
    }
    function defaultId() {
        for (const b of buttons) if (b["default"]) return b.id
        return cancelId()
    }
    onClosing: if (!answered) { answered = true; FileOps.answer(prompt.id, cancelId(), false) }
    Shortcut { sequences: ["Escape", "Meta+."]; onActivated: alert.choose(alert.cancelId()) }
    Shortcut { sequences: ["Return", "Enter"]; onActivated: alert.choose(alert.defaultId()) }

    Rectangle {
        id: card
        objectName: "jobAlert"
        anchors.fill: parent
        implicitHeight: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        WindowDragArea { window: alert; anchors.fill: parent }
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
            spacing: 0
            AppIcon { x: col.inset; name: alert.prompt.icon || "finder"; size: Tokens.portalDialogIconSize }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                objectName: "jobAlertTitle"
                x: col.inset
                width: col.width - 2 * col.inset
                text: alert.prompt.title || ""
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap; visible: info.text !== "" }
            Text {
                id: info
                visible: text !== ""
                x: col.inset
                width: col.width - 2 * col.inset
                text: alert.prompt.info || ""
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap; visible: !!alert.prompt.applyToAll }
            Item {   // "Apply to All" check box (multi-item jobs)
                visible: !!alert.prompt.applyToAll
                x: col.inset
                width: col.width - 2 * col.inset
                height: Math.max(box.height, label.implicitHeight)
                Rectangle {
                    id: box
                    anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.settingsCheckBox; height: width
                    radius: Tokens.settingsCheckBoxRadius
                    color: alert.applyToAll ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.portalDialogButton
                    border.width: alert.applyToAll ? 0 : 1
                    border.color: Tokens.portalDialogStroke
                    SFSymbol {
                        visible: alert.applyToAll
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
                TapHandler { onTapped: alert.applyToAll = !alert.applyToAll }
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Flow {
                width: col.width
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: alert.ordered
                    Rectangle {
                        required property var modelData
                        readonly property bool lit: !!modelData["default"] && Window.active
                        objectName: "jobAlertButton-" + modelData.id
                        width: alert.stacked ? col.width : (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
                                   : (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 2 * Tokens.portalDialogPadding
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: parent.modelData.text
                            font: Tokens.bodyFont
                            color: parent.lit ? "white" : parent.modelData.destructive ? Tokens.portalDialogError : Tokens.labelPrimary
                        }
                        TapHandler { id: tap; onTapped: alert.choose(parent.modelData.id) }
                    }
                }
            }
        }
    }
}
