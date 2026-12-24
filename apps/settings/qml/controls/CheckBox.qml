import QtQuick
import ShelfKit

// macOS checkbox: rounded square, accent fill + white check when on, light well when off.
Rectangle {
    id: box
    property bool checked: false
    signal toggled(bool checked)
    width: Tokens.settingsCheckbox; height: width
    radius: Tokens.settingsCheckboxRadius
    color: checked ? Tokens.accent : Tokens.settingsCheckboxOff
    border.width: checked ? 0 : 1
    border.color: Tokens.settingsSearchStroke
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Keys.onSpacePressed: box.toggled(!box.checked)
    FocusRing { target: box; targetRadius: Tokens.settingsCheckboxRadius }
    SFSymbol {
        visible: box.checked
        anchors.centerIn: parent
        name: "checkmark"; pointSize: Tokens.settingsCheckboxGlyph
        color: Tokens.settingsLabelOnAccent
    }
    // takes the press: a clickable row under it would switch it back (the same in the other controls)
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; enabled: box.enabled; onTapped: box.toggled(!box.checked) }
}
