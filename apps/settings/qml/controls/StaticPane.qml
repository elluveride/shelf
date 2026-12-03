import QtQuick
import ShelfKit

// Data-driven pane for settings Shelf can't change yet: they are shown like macOS but disabled (dimmed), so
// nothing pretends to work. sections: [{ header, footer, rows: [{ label, detail, value, kind: switch|popup|text, on }] }]
Column {
    id: pane
    property string title
    property string note
    property var sections: []
    spacing: Tokens.settingsGroupGap

    Repeater {
        model: pane.sections
        Column {
            id: sec
            required property var modelData
            required property int index
            width: pane.width
            spacing: Tokens.settingsGroupGap
            SectionHeader { visible: !!sec.modelData.header; text: sec.modelData.header || ""; first: sec.index === 0 }
            Group {
                Repeater {
                    model: sec.modelData.rows
                    SettingRow {
                        id: r
                        required property var modelData
                        label: modelData.label
                        detail: modelData.detail || ""
                        enabled: modelData.kind === "text"
                        Switch { visible: r.modelData.kind === "switch"; checked: !!r.modelData.on }
                        PopupButton { visible: r.modelData.kind === "popup"; value: r.modelData.value }
                        Text {
                            visible: r.modelData.kind === "text"
                            text: r.modelData.value || ""
                            font: Tokens.bodyFont
                            color: Tokens.labelSecondary
                        }
                    }
                }
            }
            Text {
                visible: !!sec.modelData.footer
                x: Tokens.settingsGroupPadding
                width: parent.width - 2 * x
                text: sec.modelData.footer || ""
                font: Tokens.subheadlineStyleFont
                color: Tokens.labelSecondary
                wrapMode: Text.WordWrap
            }
        }
    }
    Text {
        visible: pane.note !== ""
        x: Tokens.settingsGroupPadding
        width: parent.width - 2 * x
        text: pane.note
        font: Tokens.subheadlineStyleFont
        color: Tokens.labelTertiary
        wrapMode: Text.WordWrap
    }
}
