import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility > Display. Reduce transparency and Increase contrast are Shelf settings the shell and every Shelf app
// follow live (Tokens.reduceTransparency / increaseContrast). Pointer size, colours and shaking are KWin's (Accessibility).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    property bool failed: false
    // macOS opens its colour panel, which Shelf doesn't have
    readonly property var colours: [{ value: "#000000", text: qsTr("Black") }, { value: "#ffffff", text: qsTr("White") }].concat(
        ["graphite", "blue", "purple", "pink", "red", "orange", "yellow", "green"].map((n) => ({
            value: String(Tokens.accentPresets[n].light).toLowerCase(), text: n.charAt(0).toUpperCase() + n.slice(1) })))

    SectionHeader { text: qsTr("Display"); first: true }
    Group {
        SettingRow {
            label: qsTr("Increase contrast")
            detail: qsTr("Reduce transparency and increase the contrast of separators, secondary text and borders.")
            Switch { checked: ShellSettings.increaseContrast; onToggled: (v) => ShellSettings.increaseContrast = v }
        }
        SettingRow {
            label: qsTr("Reduce transparency")
            detail: ShellSettings.increaseContrast ? qsTr("On while Increase contrast is on.")
                                                   : qsTr("Make the menu bar, Dock, Control Center and other glass surfaces opaque.")
            enabled: !ShellSettings.increaseContrast
            Switch {
                checked: ShellSettings.reduceTransparency || ShellSettings.increaseContrast
                onToggled: (v) => ShellSettings.reduceTransparency = v
            }
        }
    }
    Group {
        SettingRow {
            label: qsTr("Differentiate without color")
            detail: qsTr("Gives each of Finder\u2019s tag colors a shape of its own.")
            Switch { objectName: "differentiate"; checked: ShellSettings.differentiateWithoutColor; onToggled: (v) => ShellSettings.differentiateWithoutColor = v }
        }
    }
    SectionHeader { text: qsTr("Pointer") }
    Group {
        Item {
            id: sizeRow
            width: parent.width
            height: 64
            readonly property var sizes: Accessibility.cursorSizes
            function indexOf(px) {
                let best = 0
                for (let i = 0; i < sizes.length; ++i)
                    if (Math.abs(sizes[i] - px) < Math.abs(sizes[best] - px)) best = i
                return best
            }
            Text {
                x: Tokens.settingsGroupPadding; y: 12
                text: qsTr("Pointer size"); font: Tokens.bodyFont; color: Tokens.labelPrimary
            }
            Slider {
                anchors { right: parent.right; rightMargin: Tokens.settingsGroupPadding }
                y: 12
                width: parent.width / 2
                steps: sizeRow.sizes.length - 1
                ticks: sizeRow.sizes.map((s, i) => i / (sizeRow.sizes.length - 1))
                labels: [{ at: 0, text: qsTr("Normal") }, { at: 1, text: qsTr("Large") }]
                value: sizeRow.indexOf(Accessibility.cursorSize) / (sizeRow.sizes.length - 1)
                onMoved: (v) => Accessibility.setCursorSize(sizeRow.sizes[Math.round(v * (sizeRow.sizes.length - 1))])
            }
        }
        SettingRow {
            label: qsTr("Shake mouse pointer to locate")
            detail: qsTr("Quickly move the mouse pointer back and forth to make it bigger.")
            Switch { objectName: "shakeToLocate"; checked: Accessibility.shakeToLocate; onToggled: (v) => Accessibility.setShakeToLocate(v) }
        }
        SettingRow {
            label: qsTr("Pointer outline color")
            PopupButton {
                objectName: "pointerOutline"
                options: pane.colours; swatch: value; value: Accessibility.pointerOutline
                onActivated: (v) => pane.failed = !Accessibility.setPointerColours(Accessibility.pointerFill, v)
            }
        }
        SettingRow {
            label: qsTr("Pointer fill color")
            PopupButton {
                objectName: "pointerFill"
                options: pane.colours; swatch: value; value: Accessibility.pointerFill
                onActivated: (v) => pane.failed = !Accessibility.setPointerColours(v, Accessibility.pointerOutline)
            }
        }
        SettingRow {
            label: ""
            detail: pane.failed ? qsTr("The pointer's color couldn't be changed: its pictures are missing or the disk is full.") : ""
            PushButton {
                objectName: "pointerReset"
                text: qsTr("Reset Colors")
                enabled: Accessibility.pointerFill !== "#000000" || Accessibility.pointerOutline !== "#ffffff"
                onClicked: pane.failed = !Accessibility.setPointerColours("#000000", "#ffffff")
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Apps that draw their own cursor pick up the new size the next time they start.")
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
}
