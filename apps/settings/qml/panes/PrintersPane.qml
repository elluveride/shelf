import QtQuick
import ShelfKit
import ShelfSettings

// Printers & Scanners: the CUPS queues and the default printer; adding one happens on CUPS' own page.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Printers.refresh()
    component Note: Text {
        x: Tokens.settingsGroupPadding
        width: parent ? parent.width - 2 * x : 0
        font: Tokens.subheadlineStyleFont; color: Tokens.labelSecondary; wrapMode: Text.WordWrap
    }

    Group {
        SettingRow {
            label: qsTr("Default printer"); enabled: Printers.printers.length > 0
            PopupButton {
                value: Printers.defaultPrinter
                text: { const p = Printers.printers.find((x) => x.isDefault); return p ? p.title : qsTr("None") }
                options: Printers.printers.map((p) => ({ value: p.name, text: p.title }))
                onActivated: (n) => Printers.setDefault(n)
            }
        }
    }
    SectionHeader { text: qsTr("Printers") }
    Group {
        SettingRow { visible: Printers.printers.length === 0; label: Printers.available ? qsTr("No Printers") : qsTr("The print service (CUPS) isn\u2019t installed"); enabled: false }
        Repeater {
            model: Printers.printers
            SettingRow {
                id: p
                required property var modelData
                label: modelData.title; icon: "printer.fill"
                Text { visible: p.modelData.isDefault; text: qsTr("Default"); font: Tokens.bodyFont; color: Tokens.labelSecondary }
            }
        }
    }
    PushButton {
        anchors.right: parent.right
        text: qsTr("Add Printer, Scanner, or Fax…"); enabled: Printers.available
        onClicked: Qt.openUrlExternally("http://localhost:631/admin")
    }
    Note { visible: Printers.available; text: qsTr("Opens the print service\u2019s own page in the browser; it asks for your login name and password.") }
}
