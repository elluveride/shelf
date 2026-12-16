import QtQuick
import ShelfKit

// org.freedesktop.impl.portal.Access (the frontend's "Allow <app> to ...?" questions: screenshots, background,
// location, camera, ...), as a Golden Gate permission alert (ref -Finder-Accessory-Permission.png:
// "Allow accessory to connect?" / Don't Allow / Allow). Choices become pop-ups or check boxes under the body.
DialogWindow {
    id: dlg
    property string appName
    property string appIcon
    property string subtitle
    property string denyLabel
    property string grantLabel
    property var choices: []          // [{ id, label, checkbox, options: [{ id, label }], value }]
    property var values: ({})
    property string accessTitle
    heading: accessTitle
    body: subtitle !== "" ? subtitle + (bodyText !== "" ? "\n\n" + bodyText : "") : bodyText
    property string bodyText
    iconName: appIcon
    cancelText: denyLabel !== "" ? denyLabel : "Don\u2019t Allow"
    okText: grantLabel !== "" ? grantLabel : "Allow"
    onAccepted: finish(0, { choices: Object.keys(values).map(k => [k, values[k]]) })
    Component.onCompleted: {
        const v = {}
        for (const c of choices) v[c.id] = c.value
        values = v
    }

    Repeater {
        model: dlg.choices
        Row {
            id: choice
            required property var modelData
            spacing: Tokens.filePanelGap
            x: Tokens.portalDialogIconInset - Tokens.portalDialogPadding
            Text {
                visible: !choice.modelData.checkbox
                anchors.verticalCenter: parent.verticalCenter
                text: choice.modelData.label + ":"
                font: Tokens.bodyFont; color: Tokens.labelPrimary
            }
            PanelPopup {
                visible: !choice.modelData.checkbox
                options: choice.modelData.options.map(o => ({ value: o.id, text: o.label }))
                value: dlg.values[choice.modelData.id]
                onActivated: (v) => { const m = Object.assign({}, dlg.values); m[choice.modelData.id] = v; dlg.values = m }
            }
            PanelCheckBox {
                visible: choice.modelData.checkbox
                text: choice.modelData.label
                checked: dlg.values[choice.modelData.id] === "true"
                onToggled: (on) => { const m = Object.assign({}, dlg.values); m[choice.modelData.id] = on ? "true" : "false"; dlg.values = m }
            }
        }
    }
}
