import QtQuick
import ShelfKit
import ShelfSettings

// Mouse > Advanced: libinput's acceleration profile and scroll speed (KWin, all mice) and the double-click
// interval (kdeglobals DoubleClickInterval, read by Qt and KDE apps).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    readonly property var m: InputDevices.mouse
    readonly property bool usable: InputDevices.hasMouse
    readonly property var clickSteps: [900, 700, 550, 400, 300, 220]

    Group {
        SettingRow {
            label: qsTr("Pointer acceleration")
            detail: qsTr("The pointer moves farther when you move the mouse faster. Turn off for 1:1 movement (flat profile).")
            enabled: pane.usable && !!pane.m.supportsPointerAccelerationProfileFlat
            Switch {
                checked: !pane.m.pointerAccelerationProfileFlat
                onToggled: (v) => {
                    InputDevices.setMouse("pointerAccelerationProfileFlat", !v)
                    InputDevices.setMouse("pointerAccelerationProfileAdaptive", v)
                }
            }
        }
        SettingRow {
            label: qsTr("Scrolling speed")
            enabled: pane.usable
            alignTop: true
            Slider {
                width: 248
                // scrollFactor 0.2 .. 3 (1 = default)
                value: Math.max(0, Math.min(1, ((pane.m.scrollFactor || 1) - 0.2) / 2.8))
                ticks: [0, 0.2857, 1]
                labels: [{ at: 0, text: qsTr("Slow") }, { at: 1, text: qsTr("Fast") }]
                onMoved: (v) => InputDevices.setMouse("scrollFactor", Math.round((0.2 + v * 2.8) * 20) / 20)
            }
        }
        SettingRow {
            label: qsTr("Double-click speed")
            alignTop: true
            Slider {
                width: 248
                steps: pane.clickSteps.length - 1
                ticks: pane.clickSteps.map((s, i) => i / (pane.clickSteps.length - 1))
                labels: [{ at: 0, text: qsTr("Slow") }, { at: 1, text: qsTr("Fast") }]
                value: {
                    let best = 0
                    for (let i = 0; i < pane.clickSteps.length; ++i)
                        if (Math.abs(pane.clickSteps[i] - InputDevices.doubleClickInterval) < Math.abs(pane.clickSteps[best] - InputDevices.doubleClickInterval)) best = i
                    return best / (pane.clickSteps.length - 1)
                }
                onMoved: (v) => InputDevices.setDoubleClickInterval(pane.clickSteps[Math.round(v * (pane.clickSteps.length - 1))])
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: InputDevices.mouseNames.length ? qsTr("Applies to: %1").arg(InputDevices.mouseNames.join(", ")) : ""
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
