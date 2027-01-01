import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Hover Text: what stands under the pointer, large, beside it, while Command is held (backend/hovertext.h). It takes no clicks
// and no keys.
Window {
    id: panel
    property bool live: true
    readonly property bool shown: live && HoverText.text !== ""
    readonly property real pad: Tokens.hoverTextPadding
    readonly property real sw: screen ? screen.width : 1440
    readonly property real sh: screen ? screen.height : 900
    width: Math.ceil(words.width + 2 * pad)
    height: Math.ceil(words.height + 2 * pad)
    color: "transparent"
    title: "shelf-hovertext"
    visible: false

    function margins() {
        const p = HoverText.at, gap = Tokens.hoverTextGap
        const below = p.y + gap + height <= sh
        return { left: Math.round(Math.max(0, Math.min(sw - width, p.x - width / 2))), top: Math.round(Math.max(0, below ? p.y + gap : p.y - gap - height)) }
    }
    function place() { LayerShell.setMargins(panel, margins()) }
    Component.onCompleted: {
        LayerShell.configure(panel, "shelf-hovertext", ["top", "left"], -1, "overlay", "none", margins())
        LayerShell.setInputRect(panel, -1, -1, 1, 1)
        visible = Qt.binding(() => shown)
    }
    onWidthChanged: place()
    onHeightChanged: place()
    Connections { target: HoverText; function onChanged() { panel.place() } }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.hoverTextRadius
        color: Qt.rgba(Tokens.settingsMenu.r, Tokens.settingsMenu.g, Tokens.settingsMenu.b, 1)
        border.width: 1
        border.color: Tokens.settingsMenuStroke
    }
    TextMetrics { id: metrics; font: words.font; text: HoverText.text }
    Text {
        id: words
        x: panel.pad; y: panel.pad
        width: Math.min(metrics.advanceWidth + 2, panel.sw * Tokens.hoverTextMaxScreen - 2 * panel.pad)
        text: HoverText.text
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        textFormat: Text.PlainText
        font { family: Tokens.bodyFont.family; pixelSize: ShellSettings.hoverTextSize }
        color: Tokens.labelPrimary
        wrapMode: Text.Wrap
        maximumLineCount: Tokens.hoverTextLines
        elide: Text.ElideRight
    }
}
