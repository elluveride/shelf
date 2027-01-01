import QtQuick
import ShelfKit
import ShelfPhone

// A glyph in a circle, as beside Messages' field
Rectangle {
    id: b
    property string symbol
    property string name
    property bool filled: false
    signal clicked()
    width: Tokens.messagesCircle; height: width; radius: width / 2
    color: area.pressed ? Tokens.messagesRow : filled ? Tokens.accent : Tokens.messagesField
    border { width: filled ? 0 : 1; color: Tokens.messagesFieldStroke }
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Accessible.role: Accessible.Button
    Accessible.name: b.name
    Accessible.onPressAction: b.clicked()
    Keys.onSpacePressed: b.clicked()
    Keys.onReturnPressed: b.clicked()
    SFSymbol { anchors.centerIn: parent; name: b.symbol; pointSize: Tokens.messagesCircleGlyph; color: b.filled ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary }
    FocusRing { target: b }
    MouseArea { id: area; anchors.fill: parent; enabled: b.enabled; onClicked: b.clicked() }
}
