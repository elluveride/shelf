import QtQuick
import QtQuick.Window
import ShelfKit

// A sheet a settings pane opens over the whole window (Hot Corners…, Add Server…, "Forget this device?"): title,
// explanation, the pane's own rows, and the buttons at the bottom right. Declare it in the pane and set `open`; it
// covers the window, not the scrolled pane. Esc = Cancel, Return = the default button, which is Cancel where
// accepting deletes something (`destructive`).
Sheet {
    id: ps
    property string title
    property string message
    property string acceptText: qsTr("Done")
    property string cancelText: qsTr("Cancel")   // "" = only the default button
    property bool acceptEnabled: true
    property bool destructive: false
    property bool returnInRows: false           // Return belongs to the sheet's own fields, not to the default button
    property bool alert: false                  // a question: Golden Gate's alert (27-Golden-Gate-Mail-Warning.png), icon on top, capsules stacked
    default property alias rows: body.data
    signal accepted()                      // the pane closes the sheet (it may refuse the input)
    signal canceled()

    parent: Window.window ? Window.window.contentItem : null
    anchors.fill: parent
    z: 10
    scrim: Tokens.sheetScrim
    panelWidth: alert ? Tokens.portalDialogChooserWidth : Tokens.settingsSheetWidth
    panelHeight: col.height + 2 * Tokens.settingsSheetPadding
    // `dismissed` (a click beside the panel) is ignored: macOS sheets stay
    function cancel() { open = false; canceled() }
    onOpenChanged: if (open) keys.forceActiveFocus()
    Shortcut { sequences: ["Escape", "Meta+."]; enabled: ps.open; onActivated: ps.cancelText !== "" ? ps.cancel() : ps.accepted() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: ps.open && !ps.returnInRows && (ps.acceptEnabled || ps.destructive); onActivated: ps.destructive ? ps.cancel() : ps.accepted() }

    Item {
        id: keys
        anchors.fill: parent
        Column {
            id: col
            x: Tokens.settingsSheetPadding; y: Tokens.settingsSheetPadding
            width: parent.width - 2 * x
            spacing: Tokens.settingsSheetSpacing
            AppIcon { visible: ps.alert; name: "system-settings"; size: Tokens.portalDialogIconSize }
            Text { visible: text !== ""; width: parent.width; wrapMode: Text.WordWrap; text: ps.title; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary }
            Text { visible: text !== ""; width: parent.width; wrapMode: Text.WordWrap; text: ps.message; font: Tokens.bodyFont; color: Tokens.labelSecondary }
            Column { id: body; visible: children.length > 0; width: parent.width; spacing: Tokens.settingsSheetSpacing }
            Column {   // the default button on top
                visible: ps.alert
                width: parent.width
                spacing: Tokens.portalDialogButtonGap
                PushButton { objectName: "alertCancel"; capsule: true; width: parent.width; primary: true; text: ps.cancelText; onClicked: ps.cancel() }
                PushButton { objectName: "alertAccept"; capsule: true; width: parent.width; destructive: ps.destructive; text: ps.acceptText; enabled: ps.acceptEnabled; onClicked: ps.accepted() }
            }
            Row {
                visible: !ps.alert
                anchors.right: parent.right
                spacing: Tokens.settingsTrailSpacing
                PushButton { objectName: "sheetCancel"; primary: ps.destructive; visible: ps.cancelText !== ""; text: ps.cancelText; onClicked: ps.cancel() }
                PushButton { objectName: "sheetAccept"; primary: !ps.destructive; destructive: ps.destructive; text: ps.acceptText; enabled: ps.acceptEnabled; onClicked: ps.accepted() }
            }
        }
    }
}
