import QtQuick
import ShelfKit
import ShelfSettings

// General: hero box, then link rows. Rows without a counterpart in Shelf are disabled.
Column {
    id: pane
    property string paneId
    signal navigate(string target)
    spacing: Tokens.settingsGroupGap

    HeroBox {
        symbol: "gearshape"; tint: "grey"; title: qsTr("General")
        description: qsTr("Manage your overall setup and preferences for Shelf, such as storage, date and time, language and region, and more.")
    }
    Group {
        LinkRow { label: qsTr("About"); icon: "laptopcomputer"; iconColor: "grey"; target: "general/about"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Software Update"); icon: "arrow.clockwise"; iconColor: "grey"; target: "general/update"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Storage"); icon: "internaldrive"; iconColor: "grey"; target: "general/storage"; onOpen: (t) => pane.navigate(t) }
    }
    Group {
        LinkRow { label: qsTr("Phone & Continuity"); detail: qsTr("Your Android phone here: notifications, texts, files, calls and its screen."); icon: "iphone"; iconColor: "green"; target: "phone"; onOpen: SystemInfo.openPhone() }
    }
    Group {
        LinkRow { label: qsTr("Date & Time"); icon: "calendar"; iconColor: "blue"; target: "general/datetime"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Language & Region"); icon: "globe"; iconColor: "blue"; target: "general/language"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Login Items & Extensions"); icon: "list.bullet"; iconColor: "grey"; target: "general/login"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Sharing"); icon: "person.2.fill"; iconColor: "grey"; target: "general/sharing"; onOpen: (t) => pane.navigate(t) }
        LinkRow { label: qsTr("Startup Disk"); icon: "internaldrive"; iconColor: "grey"; target: "general/startup"; onOpen: (t) => pane.navigate(t) }
    }
}
