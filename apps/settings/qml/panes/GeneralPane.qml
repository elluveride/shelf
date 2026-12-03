import QtQuick
import ShelfKit
import ShelfSettings

// General: hero box, then link rows. Rows Shelf can show for real open read-only sub-panes; the rest are disabled.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    Group {
        Column {
            width: parent.width
            topPadding: 26; bottomPadding: 18; spacing: 6
            PaneIcon { anchors.horizontalCenter: parent.horizontalCenter; size: Tokens.settingsHeroIcon; symbol: "gearshape"; tint: "grey" }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("General"); font: Tokens.title1StyleEmphasizedFont; color: Tokens.labelPrimary
            }
            Text {
                width: parent.width - 40; anchors.horizontalCenter: parent.horizontalCenter
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                text: qsTr("Manage your overall setup and preferences for Shelf, such as storage, date and time, language and region, and more.")
                font: Tokens.bodyFont; color: Tokens.labelSecondary
            }
        }
    }
    Group {
        LinkRow { label: qsTr("About"); icon: "laptopcomputer"; iconColor: "grey"; target: "general/about"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Software Update"); icon: "arrow.clockwise"; iconColor: "grey"; target: "" }
        LinkRow { label: qsTr("Storage"); icon: "internaldrive"; iconColor: "grey"; target: "general/storage"; onOpen: (t) => pane.navigate(t) }
    }
    Group {
        LinkRow { label: qsTr("AirDrop & Continuity"); icon: "airdrop"; iconColor: "blue"; target: "" }
    }
    Group {
        LinkRow { label: qsTr("Date & Time"); icon: "calendar"; iconColor: "blue"; target: "general/datetime"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Language & Region"); icon: "globe"; iconColor: "blue"; target: "general/language"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Login Items & Extensions"); icon: "list.bullet"; iconColor: "grey"; target: "" }
        LinkRow { label: qsTr("Sharing"); icon: "person.2.fill"; iconColor: "grey"; target: "" }
        LinkRow { label: qsTr("Startup Disk"); icon: "internaldrive"; iconColor: "grey"; target: "" }
    }
}
