import QtQuick
import ShelfKit
import ShelfFinder

// A Get Info section: disclosure chevron + bold-ish title, right-aligned labels and values, optional checkboxes
// and a preview image.
Column {
    id: s
    property string title
    property bool expanded: false
    property var rows: []
    property var checks: []
    property string preview: ""
    property string previewMime: ""
    default property alias content: extra.data   // custom rows (editable name, comments)
    width: parent ? parent.width : 300

    Rectangle { width: parent.width; height: 1; color: Tokens.finderDivider }
    Item {
        width: parent.width; height: Tokens.finderInfoSectionHeight
        SFSymbol {
            x: 8; anchors.verticalCenter: parent.verticalCenter
            name: "chevron.right"; pointSize: 7; color: Tokens.labelSecondary
            rotation: s.expanded ? 90 : 0
        }
        Text {
            x: 22; anchors.verticalCenter: parent.verticalCenter
            text: s.title; font: Tokens.subheadlineStyleFont; color: Tokens.labelPrimary
        }
        TapHandler { onTapped: s.expanded = !s.expanded }
    }
    Column {
        visible: s.expanded
        width: parent.width
        bottomPadding: 6
        Repeater {
            model: s.rows
            Item {
                required property var modelData
                width: s.width
                height: Math.max(Tokens.finderInfoRowHeight, v.implicitHeight)
                Text {
                    width: Tokens.finderInfoLabelWidth
                    horizontalAlignment: Text.AlignRight
                    text: parent.modelData[0]; font: Tokens.caption1StyleEmphasizedFont; color: Tokens.labelPrimary
                }
                Text {
                    id: v
                    x: Tokens.finderInfoLabelWidth + 6
                    width: s.width - x - 10
                    text: parent.modelData[1] || "--"; font: Tokens.caption1StyleFont; color: Tokens.labelPrimary
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }
            }
        }
        Item { visible: s.checks.length > 0; width: 1; height: 8 }
        Repeater {
            model: s.checks
            Row {   // [label, checked, toggle()] - toggle optional
                id: checkRow
                required property var modelData
                x: Tokens.finderInfoLabelWidth - 30
                height: 20
                spacing: 6
                opacity: modelData[2] ? 1 : 0.5
                TapHandler { enabled: !!checkRow.modelData[2]; onTapped: checkRow.modelData[2]() }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 14; height: 14; radius: 3.5
                    color: parent.modelData[1] ? (Window.active ? Tokens.accent : Tokens.controlAccentInactive) : Tokens.finderField
                    border.width: 1; border.color: Tokens.separator
                    SFSymbol { visible: parent.parent.modelData[1]; anchors.centerIn: parent; name: "checkmark"; pointSize: 8; color: "white" }
                }
                Text { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData[0]; font: Tokens.caption1StyleFont; color: Tokens.labelPrimary }
            }
        }
        Column { id: extra; width: s.width }
        Rectangle {
            visible: s.preview !== ""
            x: 14; width: s.width - 28; height: Tokens.finderInfoPreview
            color: "transparent"
            border.width: 1; border.color: Tokens.separator
            FileIcon {
                anchors.centerIn: parent
                size: Tokens.finderInfoPreview - 10
                url: s.preview; mime: s.previewMime; thumbable: s.preview !== ""
            }
        }
    }
}
