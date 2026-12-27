import QtQuick
import ShelfKit

// org.freedesktop.impl.portal.AppChooser ("Open With" for apps that open a file or link through the portal:
// Flatpaks, browsers' downloads, ...): a Golden Gate alert with the candidate apps as a list (icon + name), the
// last choice preselected, Cancel / Open. Double-click opens. UpdateChoices replaces the list while it is open.
DialogWindow {
    id: dlg
    property var apps: []            // [{ id, name, icon }]
    property string selectedId: ""
    property string fileName
    property string contentDescription
    cardWidth: Tokens.portalDialogChooserWidth
    iconName: "finder"
    heading: fileName !== "" ? "Choose an app to open \u201c" + fileName + "\u201d" : "Choose an app"
    body: contentDescription
    okText: "Open"
    okEnabled: selectedId !== ""
    onAccepted: finish(0, { choice: selectedId })
    onAppsChanged: if (!apps.some(a => a.id === selectedId)) selectedId = apps.length > 0 ? apps[0].id : ""

    Rectangle {
        width: parent.width
        height: Math.min(dlg.apps.length, Tokens.portalDialogListRows) * Tokens.portalDialogListRowHeight + 8
        radius: Tokens.portalDialogListRadius
        color: Tokens.portalDialogListBackground
        border.width: 1
        border.color: Tokens.portalDialogStroke
        ListView {
            id: list
            Scroller { of: list }
            anchors.fill: parent
            anchors.margins: 4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: dlg.apps
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool selected: modelData.id === dlg.selectedId
                width: list.width
                height: Tokens.portalDialogListRowHeight
                radius: Tokens.portalDialogListRadius - 4
                color: !selected ? "transparent" : Window.active ? Tokens.accent : Tokens.finderSelectionInactive
                AppIcon {
                    x: 8
                    anchors.verticalCenter: parent.verticalCenter
                    name: row.modelData.icon
                    size: Tokens.portalDialogListIcon
                }
                Text {
                    x: 8 + Tokens.portalDialogListIcon + 8
                    width: parent.width - x - 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.name
                    font: Tokens.bodyFont
                    color: row.selected && row.Window.active ? "white" : Tokens.labelPrimary
                    elide: Text.ElideRight
                }
                TapHandler {
                    onTapped: dlg.selectedId = row.modelData.id
                    onDoubleTapped: { dlg.selectedId = row.modelData.id; dlg.accept() }
                }
            }
        }
    }
}
