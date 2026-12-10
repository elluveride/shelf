import QtQuick
import ShelfKit
import ShelfSettings

// Accessibility > Display. Reduce transparency and Increase contrast are Shelf settings the shell and every Shelf app
// follow live (Tokens.reduceTransparency / increaseContrast). Pointer size is KWin's cursor size (kcminputrc).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap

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
