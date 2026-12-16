import QtQuick
import ShelfKit

// The strip above the buttons with the app's filters ("Format:" pop-up) and choices (pop-ups and check boxes),
// i.e. what macOS apps put in a panel's accessory view.
Item {
    id: acc
    required property var request
    readonly property bool hasFilters: request.filters.length > 1
    readonly property bool wanted: hasFilters || request.choices.length > 0
    height: wanted ? Tokens.filePanelAccessoryHeight : 0
    visible: wanted
    signal filterPicked(int index)

    Rectangle { width: parent.width; height: 1; color: Tokens.filePanelSeparator }
    Row {
        anchors.centerIn: parent
        spacing: 2 * Tokens.filePanelButtonGap
        Row {
            visible: acc.hasFilters
            spacing: Tokens.filePanelGap
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Format:"
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
            }
            PanelPopup {
                minWidth: 160
                options: acc.request.filters.map((f, i) => ({ value: i, text: f.name }))
                value: acc.request.filterIndex
                onActivated: (v) => { acc.request.filterIndex = v; acc.filterPicked(v) }
            }
        }
        Repeater {
            model: acc.request.choices
            Row {
                id: choice
                required property var modelData
                readonly property string current: acc.request.choiceValues[modelData.id] || ""
                spacing: Tokens.filePanelGap
                Text {
                    visible: !choice.modelData.checkbox
                    anchors.verticalCenter: parent.verticalCenter
                    text: choice.modelData.label + ":"
                    font: Tokens.bodyFont
                    color: Tokens.labelPrimary
                }
                PanelPopup {
                    visible: !choice.modelData.checkbox
                    minWidth: 120
                    options: choice.modelData.options.map(o => ({ value: o.id, text: o.label }))
                    value: choice.current
                    onActivated: (v) => acc.request.setChoice(choice.modelData.id, v)
                }
                PanelCheckBox {
                    visible: choice.modelData.checkbox
                    text: choice.modelData.label
                    checked: choice.current === "true"
                    onToggled: (on) => acc.request.setChoice(choice.modelData.id, on ? "true" : "false")
                }
            }
        }
    }
}
