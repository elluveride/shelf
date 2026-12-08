import QtQuick
import ShelfKit
import ShelfSetup

// Accent colour: shell.conf [Appearance] accent (System Settings > Appearance > Theme > Color). Highlight colour
// is shown the way Settings shows it: disabled, because Shelf can't apply one yet.
SetupPage {
    id: page
    symbol: "paintpalette"
    title: qsTr("Accent Color")
    subtitle: qsTr("The color of buttons, switches, selections and focus rings across Shelf.")
    readonly property var names: ["multicolor", "blue", "purple", "pink", "red", "orange", "yellow", "green", "graphite"]
    readonly property real dot: Tokens.settingsColorDot * 1.25

    Column {
        width: parent.width
        y: 16
        spacing: 26
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Tokens.settingsColorDotPitch * 1.25 - page.dot
            Repeater {
                model: page.names
                Item {
                    id: cell
                    required property string modelData
                    width: page.dot; height: page.dot + 22
                    ColorDot {
                        objectName: "accent-" + cell.modelData
                        width: page.dot; height: page.dot
                        name: cell.modelData
                        color: Tokens.accentPresets[cell.modelData]
                               ? (Tokens.dark ? Tokens.accentPresets[cell.modelData].dark : Tokens.accentPresets[cell.modelData].light)
                               : "transparent"
                        selected: ShellSettings.accentColor === cell.modelData
                        onClicked: ShellSettings.accentColor = cell.modelData
                    }
                    Text {
                        visible: ShellSettings.accentColor === cell.modelData
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: page.dot + 8
                        text: cell.modelData.charAt(0).toUpperCase() + cell.modelData.slice(1)
                        font: Tokens.subheadlineStyleFont
                        color: Tokens.labelSecondary
                    }
                }
            }
        }
        // live preview in the chosen colour
        Group {
            Item {
                width: parent.width; height: 56
                Row {
                    anchors.centerIn: parent
                    spacing: 28
                    Switch { checked: true; anchors.verticalCenter: parent.verticalCenter }
                    Slider { width: 160; value: 0.6; anchors.verticalCenter: parent.verticalCenter }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: sel.implicitWidth + 8; height: sel.implicitHeight + 2; radius: 3
                        color: Qt.alpha(Tokens.accent, 0.35)
                        Text { id: sel; anchors.centerIn: parent; text: qsTr("Selected text"); font: Tokens.bodyFont; color: Tokens.labelPrimary }
                    }
                    SetupButton { text: qsTr("Button"); primary: true; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
        Group {
            SettingRow {
                objectName: "highlightRow"
                label: qsTr("Text highlight color")
                detail: qsTr("Follows the accent color. Shelf can't set a separate one yet.")
                enabled: false
                PopupButton { value: qsTr("Automatic"); swatch: Qt.alpha(Tokens.accent, 0.5) }
            }
        }
    }
}
