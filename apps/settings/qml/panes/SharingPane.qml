import QtQuick
import ShelfKit
import ShelfSettings

// General > Sharing: the services other computers can reach, switched through systemd (its password sheet is polkit's).
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    width: parent ? parent.width : 0
    spacing: Tokens.settingsGroupGap
    Component.onCompleted: Sharing.refresh()
    function service(id) { return Sharing.services.find((s) => s.id === id) || { installed: false, on: false, unit: "" } }

    component ServiceRow: SettingRow {
        id: row
        property var service
        property string about
        property string missing
        detail: service.installed ? about : missing
        enabled: service.installed && !Sharing.busy
        Switch { checked: row.service.on; onToggled: (v) => Sharing.setService(row.service.unit, v) }
    }
    SectionHeader { first: true; text: qsTr("Content & Media") }
    Group {
        ServiceRow { label: qsTr("File Sharing"); service: pane.service("files"); about: qsTr("Windows file sharing (Samba)"); missing: qsTr("Needs the samba package") }
    }
    SectionHeader { text: qsTr("Advanced") }
    Group {
        ServiceRow { label: qsTr("Remote Login"); service: pane.service("login"); about: qsTr("Log in with SSH: ssh %1").arg(Sharing.hostName + ".local"); missing: qsTr("Needs the openssh package") }
        SettingRow { label: qsTr("Local hostname"); Text { text: Sharing.hostName + ".local"; font: Tokens.bodyFont; color: Tokens.labelSecondary } }
    }
}
