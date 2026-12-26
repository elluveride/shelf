import QtQuick
import QtQuick.Window
import ShelfKit

// A sheet over the Settings window: pane icon, bold title, message, the caller's rows, then Cancel / the default
// button (and an optional extra button at the left). Esc cancels, Return accepts (cancels too where
// accepting deletes something: `destructive`). Belongs to the pane that declares it.
Sheet {
    id: s
    property string symbol
    property string title
    property string message
    property string acceptText
    property bool acceptEnabled: true
    property bool destructive: false
    property string cancelText: qsTr("Cancel")   // "" = no cancel button
    property string extraText
    property Item host                            // the pane: the sheet covers its window
    default property alias rows: slot.data
    signal accepted()
    signal canceled()        // Esc
    signal cancelClicked()   // the button
    signal extra()

    parent: host && host.Window.contentItem ? host.Window.contentItem : null
    anchors.fill: parent
    z: 100
    panelWidth: Tokens.settingsWifiSheetWidth
    color: Qt.rgba(Tokens.finderSheet.r, Tokens.finderSheet.g, Tokens.finderSheet.b, 1)   // no blur in here: list text shone through
    panelHeight: col.height + 2 * Tokens.settingsWifiSheetPadding
    function accept() { if (open && acceptEnabled) accepted() }
    onOpenChanged: if (open) keys.forceActiveFocus()

    Item {
        id: keys
        anchors.fill: parent
        Keys.onEscapePressed: s.canceled()
        Keys.onReturnPressed: s.destructive ? s.cancelClicked() : s.accept()
        Keys.onEnterPressed: s.destructive ? s.cancelClicked() : s.accept()

        Column {
            id: col
            x: Tokens.settingsWifiSheetPadding; y: x
            width: parent.width - 2 * x
            spacing: Tokens.settingsWifiSheetGap
            Row {
                width: parent.width
                spacing: Tokens.settingsWifiSheetGap
                PaneIcon { id: glyph; size: Tokens.settingsWifiSheetIcon; symbol: s.symbol; tint: "blue" }
                Column {
                    width: parent.width - glyph.width - parent.spacing
                    spacing: Tokens.settingsWifiSheetTextGap
                    Text {
                        objectName: "sheetTitle"
                        width: parent.width
                        text: s.title; font: Tokens.headlineStyleFont; color: Tokens.labelPrimary; wrapMode: Text.Wrap
                    }
                    Text {
                        visible: s.message !== ""
                        width: parent.width
                        text: s.message; font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.Wrap
                    }
                }
            }
            Column { id: slot; width: parent.width; spacing: Tokens.settingsWifiFieldGap; visible: height > 0 }
            Item {
                width: parent.width; height: Tokens.settingsButtonHeight
                PushButton { objectName: "sheetExtra"; visible: s.extraText !== ""; text: s.extraText; onClicked: s.extra() }
                Row {
                    anchors.right: parent.right
                    spacing: Tokens.settingsTrailSpacing
                    PushButton { objectName: "sheetCancel"; primary: s.destructive; visible: s.cancelText !== ""; text: s.cancelText; onClicked: s.cancelClicked() }
                    PushButton { objectName: "sheetAccept"; primary: !s.destructive; destructive: s.destructive; enabled: s.acceptEnabled; text: s.acceptText; onClicked: s.accept() }
                }
            }
        }
    }
}
