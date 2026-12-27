import QtQuick
import ShelfKit

// A macOS check box with its label ("Show password", "Remember this password in my keychain").
Item {
    id: c
    property bool checked: false
    property string text
    implicitWidth: box.width + Tokens.netAlertCheckGap + label.implicitWidth
    implicitHeight: Math.max(box.height, label.height)
    Rectangle {
        id: box
        y: Math.round((metrics.height - height) / 2)   // on the label's first line
        width: Tokens.netAlertCheckSize; height: width
        radius: Tokens.netAlertCheckRadius
        color: c.checked ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.filePanelField
        border.width: c.checked ? 0 : 1
        border.color: Tokens.filePanelFieldStroke
        SFSymbol { anchors.centerIn: parent; visible: c.checked; name: "checkmark"; pointSize: box.width * 0.62; color: "white" }
    }
    Text {
        id: label
        x: box.width + Tokens.netAlertCheckGap
        width: c.width - x
        wrapMode: Text.Wrap
        text: c.text
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    FontMetrics { id: metrics; font: Tokens.bodyFont }
    TapHandler { onTapped: c.checked = !c.checked }
}
