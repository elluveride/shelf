import QtQuick
import QtQuick.Window
import ShelfKit

// Golden Gate alert window for portal dialogs (ref 27-Golden-Gate-Finder-Accessory-Permission.png: a 260 pt card,
// 52 pt icon top-left, bold title, body, then side-by-side capsule buttons, the default one accent-filled).
// `request` is the C++ DialogRequest; finish(response, results) answers the portal call (0 ok, 1 cancelled).
// Extra content (the Open With list, check boxes) goes between the body and the buttons.
Window {
    id: dlg
    required property var request
    property string appId               // the app that asked (the window carries its app id, see panelhost.cpp)
    property string iconName: ""        // AppIcon name (app id / theme icon)
    property string iconSource: ""      // or an image URL
    property string heading
    property string body
    property string cancelText: "Cancel"
    property string okText: "OK"
    property bool okEnabled: true
    property real cardWidth: Tokens.portalDialogWidth
    default property alias content: extra.data
    signal finished()
    signal accepted()

    function finish(response, results) {
        if (request && !request.finished) request.finish(response, results || {})
        dlg.close()
        dlg.finished()
    }
    function accept() { if (okEnabled) dlg.accepted() }

    flags: Qt.Dialog | Qt.FramelessWindowHint
    color: "transparent"
    title: heading
    width: cardWidth
    height: card.implicitHeight
    onClosing: if (request && !request.finished) request.finish(1, {})

    Shortcut { sequences: ["Escape", "Ctrl+."]; onActivated: dlg.finish(1, {}) }
    Shortcut { sequences: ["Return", "Enter"]; onActivated: dlg.accept() }

    Rectangle {
        id: card
        anchors.fill: parent
        implicitHeight: col.implicitHeight + Tokens.portalDialogIconTop + Tokens.portalDialogPadding
        radius: Tokens.portalDialogRadius
        color: Tokens.portalDialogBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        WindowDragArea { window: dlg; anchors.fill: parent }
        Rectangle {   // window rim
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
            spacing: 0
            Item {
                width: parent.width; height: Tokens.portalDialogIconSize
                AppIcon {
                    visible: dlg.iconSource === ""
                    x: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
                    name: dlg.iconName !== "" ? dlg.iconName : "finder"
                    size: Tokens.portalDialogIconSize
                }
                Image {
                    visible: dlg.iconSource !== ""
                    x: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
                    width: Tokens.portalDialogIconSize; height: width
                    sourceSize: Qt.size(width * 2, height * 2)
                    source: dlg.iconSource
                    fillMode: Image.PreserveAspectFit
                }
            }
            Item { width: 1; height: Tokens.portalDialogTitleGap }
            Text {
                x: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
                width: parent.width - 2 * x
                text: dlg.heading
                font: Tokens.headlineStyleFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Item { width: 1; height: Tokens.portalDialogBodyGap; visible: dlg.body !== "" }
            Text {
                visible: dlg.body !== ""
                x: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
                width: parent.width - 2 * x
                text: dlg.body
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                wrapMode: Text.Wrap
            }
            Column {
                id: extra
                width: parent.width
                topPadding: children.length > 0 ? Tokens.portalDialogTitleGap : 0
                spacing: Tokens.portalDialogBodyGap
            }
            Item { width: 1; height: Tokens.portalDialogButtonsTop }
            Row {
                spacing: Tokens.portalDialogButtonGap
                Repeater {
                    model: [[dlg.cancelText, false], [dlg.okText, true]]
                    Rectangle {
                        required property var modelData
                        readonly property bool lit: modelData[1] && dlg.okEnabled && Window.active
                        width: (col.width - Tokens.portalDialogButtonGap) / 2
                        height: Tokens.portalDialogButtonHeight
                        radius: height / 2
                        color: lit ? (tap.pressed ? Qt.darker(Tokens.accent, Tokens.settingsPressedDarken) : Tokens.accent)
                                   : (tap.pressed ? Tokens.portalDialogButtonPressed : Tokens.portalDialogButton)
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 16
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: parent.modelData[0]
                            font: Tokens.bodyFont
                            color: parent.lit ? "white" : parent.modelData[1] ? Tokens.filePanelControlTextDisabled : Tokens.labelPrimary
                        }
                        TapHandler {
                            id: tap
                            enabled: !parent.modelData[1] || dlg.okEnabled
                            onTapped: parent.modelData[1] ? dlg.accept() : dlg.finish(1, {})
                        }
                    }
                }
            }
        }
    }
}
