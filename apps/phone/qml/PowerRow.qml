import QtQuick
import ShelfKit
import ShelfPhone

// The switch for all of it
Group {
    SettingRow {
        label: qsTr("Phone")
        detail: qsTr("Off closes the port and ends the service. Your phone stays known.")
        Switch {
            objectName: "phoneSwitch"
            checked: Phone.on
            Accessible.role: Accessible.CheckBox
            Accessible.name: qsTr("Phone")
            Accessible.checkable: true
            Accessible.checked: checked
            Accessible.onPressAction: toggled(!checked)
            onToggled: (on) => Phone.turn(on)
        }
    }
}
