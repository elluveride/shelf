import QtQuick
import ShelfKit

// A Focus mode's name, icon and colour: the Add Focus… sheet and the mode's own pane. Edits come out as signals, so the
// sheet keeps a draft and the pane writes at once.
Column {
    id: look
    property string name
    property string icon: "star"
    property string color: "blue"
    signal nameEdited(string name)
    signal iconPicked(string icon)
    signal colorPicked(string color)
    signal accepted()
    readonly property var icons: ["moon.fill", "bed.double.fill", "briefcase.fill", "person.fill", "person.2.fill", "graduationcap",
        "book.fill", "gamecontroller", "figure.walk.motion", "music.note", "headphones", "desktopcomputer", "house", "hammer",
        "paintpalette", "lightbulb.fill", "star", "bolt.fill"]
    readonly property var colors: ["indigo", "purple", "pink", "red", "orange", "green", "cyan", "blue", "grey"]
    width: parent ? parent.width : 0
    spacing: Tokens.settingsSheetSpacing
    function focusName() { field.focusInput() }

    SheetField {
        id: field
        labelWidth: Tokens.focusLabelWidth
        label: qsTr("Name:")
        placeholder: qsTr("Focus name")
        inputName: "focusName"
        text: look.name
        onTextChanged: if (text !== look.name) look.nameEdited(text)
        onAccepted: look.accepted()
    }
    Item {
        width: parent.width
        height: grid.height
        Text { width: Tokens.focusLabelWidth; horizontalAlignment: Text.AlignRight; y: (Tokens.focusIconCell - height) / 2; text: qsTr("Icon:"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
        Grid {
            id: grid
            x: Tokens.focusLabelWidth + Tokens.settingsWifiLabelGap
            columns: Math.floor((parent.width - x + spacing) / (Tokens.focusIconCell + spacing))
            spacing: Tokens.focusIconGap
            Repeater {
                model: look.icons
                Rectangle {
                    id: cell
                    required property string modelData
                    readonly property bool chosen: modelData === look.icon
                    objectName: "focusIcon-" + modelData
                    width: Tokens.focusIconCell; height: width; radius: width / 2
                    color: chosen ? tint(look.color) : Tokens.settingsControl
                    function tint(n) { return Tokens["settingsIcon" + n.charAt(0).toUpperCase() + n.slice(1)] || Tokens.accent }
                    SFSymbol { anchors.centerIn: parent; name: cell.modelData; pointSize: Tokens.focusIconGlyph; color: cell.chosen ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary }
                    TapHandler { onTapped: look.iconPicked(cell.modelData) }
                }
            }
        }
    }
    Item {
        width: parent.width
        height: Tokens.settingsColorDot
        Text { width: Tokens.focusLabelWidth; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Color:"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
        Row {
            x: Tokens.focusLabelWidth + Tokens.settingsWifiLabelGap
            spacing: Tokens.focusColorGap
            Repeater {
                model: look.colors
                ColorDot {
                    required property string modelData
                    objectName: "focusColor-" + modelData
                    name: modelData
                    color: Tokens["settingsIcon" + modelData.charAt(0).toUpperCase() + modelData.slice(1)]
                    selected: modelData === look.color
                    onClicked: look.colorPicked(modelData)
                }
            }
        }
    }
}
