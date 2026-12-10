import QtQuick
import ShelfKit

// Golden Gate checkbox: rounded square, accent fill with a white check when on.
Item {
    id: cb
    property bool checked: false
    signal toggled(bool checked)
    implicitWidth: Tokens.settingsCheckBox
    implicitHeight: Tokens.settingsCheckBox
    width: implicitWidth; height: implicitHeight
    opacity: enabled ? 1 : 0.45

    Rectangle {
        anchors.fill: parent
        radius: Tokens.settingsCheckBoxRadius
        color: cb.checked ? Tokens.accent : Tokens.settingsControl
        border.width: cb.checked ? 0 : 1
        border.color: Tokens.separator
        SFSymbol {
            anchors.centerIn: parent
            visible: cb.checked
            name: "checkmark"; pointSize: 9; color: "white"
        }
    }
    TapHandler {
        enabled: cb.enabled
        onTapped: cb.toggled(!cb.checked)
    }
}
