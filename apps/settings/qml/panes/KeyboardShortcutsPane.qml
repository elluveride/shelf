import QtQuick
import ShelfKit
import ShelfSettings

// Keyboard > Keyboard Shortcuts…: every active global shortcut (kglobalshortcutsrc), one group per component, in
// macOS key notation. Read-only: KDE's kglobalaccel owns the bindings.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    readonly property var all: KeyboardSettings.shortcuts()
    readonly property var groups: {
        const out = []
        for (const s of all) {
            let g = out.find((x) => x.component === s.component)
            if (!g) { g = { component: s.component, name: s.componentName, items: [] }; out.push(g) }
            g.items.push(s)
        }
        return out
    }

    Text {
        visible: pane.groups.length === 0
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("No global shortcuts are set (kglobalshortcutsrc is empty).")
        font: Tokens.bodyFont; color: Tokens.labelSecondary
        wrapMode: Text.WordWrap
    }
    Repeater {
        model: pane.groups
        Column {
            id: comp
            required property var modelData
            required property int index
            width: pane.width
            spacing: Tokens.settingsGroupGap
            SectionHeader { text: comp.modelData.name; first: comp.index === 0 }
            Group {
                Repeater {
                    model: comp.modelData.items
                    SettingRow {
                        id: shortcutRow
                        required property var modelData
                        required property int index
                        topSeparator: index > 0
                        label: modelData.description
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: shortcutRow.modelData.shortcut
                            font: Tokens.bodyFont; color: Tokens.labelSecondary
                        }
                    }
                }
            }
        }
    }
    Text {
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: qsTr("Shortcuts are owned by KDE's global shortcut service; Shelf shows them here but doesn't change them.")
        font: Tokens.subheadlineStyleFont; color: Tokens.labelTertiary
        wrapMode: Text.WordWrap
    }
}
