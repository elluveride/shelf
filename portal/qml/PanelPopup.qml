import QtQuick
import ShelfKit

// macOS pop-up button: a grey capsule with the current item and up/down chevrons (path popup, Format, choices).
// options: [{ text, value, icon, symbol }]; `value` is the current one.
Rectangle {
    id: pb
    property var options: []
    property var value
    property string symbol: ""          // leading glyph (path popup: folder)
    property string iconSource: ""
    property real minWidth: 0
    readonly property string text: {
        for (let i = 0; i < options.length; ++i)
            if (options[i].value === value) return options[i].text
        return value === undefined ? "" : String(value)
    }
    signal activated(var value)
    // from the label's own width (the Row's width depends on ours: using it here was a binding loop -> 0 wide)
    readonly property real leadWidth: symbol !== "" || iconSource !== "" ? 22 : 0
    implicitWidth: Math.max(minWidth, leadWidth + label.implicitWidth + chev.width + 12 + 2 * Tokens.filePanelButtonPadding)
    implicitHeight: Tokens.filePanelControlHeight
    width: implicitWidth; height: implicitHeight
    radius: Tokens.filePanelControlHeight / 2
    color: tap.pressed || menu.opened ? Tokens.filePanelControlPressed : Tokens.filePanelControl
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity

    Row {
        id: row
        x: Tokens.filePanelButtonPadding - 4
        height: parent.height
        spacing: 6
        Image {
            visible: pb.iconSource !== ""
            anchors.verticalCenter: parent.verticalCenter
            width: 16; height: 16
            sourceSize: Qt.size(32, 32)
            source: pb.iconSource
        }
        SFSymbol {
            visible: pb.symbol !== "" && pb.iconSource === ""
            anchors.verticalCenter: parent.verticalCenter
            name: pb.symbol; pointSize: Tokens.filePanelSymbol
            color: Tokens.finderGlyph
        }
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, pb.width - 2 * Tokens.filePanelButtonPadding - chev.width - 12 - pb.leadWidth)
            text: pb.text
            font: Tokens.bodyFont
            color: Tokens.filePanelControlText
            elide: Text.ElideMiddle
        }
    }
    SFSymbol {
        id: chev
        anchors.right: parent.right; anchors.rightMargin: Tokens.filePanelButtonPadding - 4
        anchors.verticalCenter: parent.verticalCenter
        name: "chevron.up.chevron.down"; pointSize: Tokens.filePanelChevronSymbol + 1
        color: Tokens.filePanelControlText
    }
    TapHandler {
        id: tap
        enabled: pb.enabled && pb.options.length > 0
        onTapped: menu.popupFor(pb)
    }
    PanelMenu {
        id: menu
        aligned: true
        items: pb.options.map(o => Object.assign({ checked: o.value === pb.value }, o))
        onPicked: (v) => { if (v !== pb.value) pb.activated(v) }
    }
}
