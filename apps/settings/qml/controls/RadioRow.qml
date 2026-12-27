import QtQuick
import ShelfKit

// One choice of a few in a sheet: round button, label, and what it means below. The arrows go to the neighbouring RadioRow.
Item {
    id: r
    property string label
    property string detail
    property bool checked: false
    signal chosen()
    width: parent ? parent.width : 0
    height: Math.max(dot.height, texts.height)
    opacity: enabled ? 1 : Tokens.settingsDisabledOpacity
    activeFocusOnTab: enabled
    Accessible.role: Accessible.RadioButton
    Accessible.name: label
    Accessible.description: detail
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onPressAction: if (enabled) chosen()
    function step(by) {
        const all = parent.children
        for (let i = 0; i < all.length; ++i)
            if (all[i] === r) {
                const next = all[i + by]
                if (next && next.chosen && next.enabled) { next.forceActiveFocus(); next.chosen() }
                return
            }
    }
    Keys.onSpacePressed: chosen()
    Keys.onUpPressed: step(-1)
    Keys.onDownPressed: step(1)
    Rectangle {
        id: dot
        y: Math.round((name.height - height) / 2)
        width: Tokens.settingsCheckbox; height: width; radius: width / 2
        color: r.checked ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.settingsCheckboxOff
        border.width: r.checked ? 0 : 1
        border.color: Tokens.settingsSearchStroke
        FocusRing { target: dot; targetRadius: dot.radius; visible: r.activeFocus }
        Rectangle { visible: r.checked; anchors.centerIn: parent; width: Math.round(parent.width * 0.4); height: width; radius: width / 2; color: Tokens.settingsLabelOnAccent }
    }
    Column {
        id: texts
        anchors { left: dot.right; leftMargin: Tokens.settingsWifiLabelGap; right: parent.right }
        Text { id: name; width: parent.width; text: r.label; font: Tokens.bodyFont; color: Tokens.labelPrimary; wrapMode: Text.WordWrap }
        Text { visible: text !== ""; width: parent.width; text: r.detail; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap }
    }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; enabled: r.enabled; onTapped: r.chosen() }
}
