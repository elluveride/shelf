import QtQuick
import ShelfKit

// Updates: pending updates with Update All, then everything installed (Open). The lists come from the backend's
// read-only listing of the user and system Flatpak installations.
Page {
    id: page
    title: qsTr("Updates")
    readonly property var pending: store.revision >= 0 ? store.updates() : []
    // everything else that's installed (apps with a pending update are listed above already)
    readonly property var installedApps: store.revision >= 0
                                         ? store.installed().filter(a => store.updateIds.indexOf(a.id) < 0) : []
    readonly property bool anyIdle: {
        store.revision
        for (const a of pending)
            if (store.stateName(a.id) === "update")
                return true
        return false
    }

    function open(id) { page.router.openPage("app:" + id) }

    Column {
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        Item {
            width: parent.width
            height: Math.max(availableHeader.implicitHeight, updateAll.height)
            SectionHeader {
                id: availableHeader
                width: parent.width - updateAll.width - Tokens.appStoreAppRowGap
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Available")
            }
            GetButton {
                id: updateAll
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: page.pending.length > 0
                large: true
                label: qsTr("Update All")
                opacity: page.anyIdle ? 1 : Tokens.appStoreDisabledOpacity
                onClicked: store.updateAll()
            }
        }
        EmptyState {
            visible: page.pending.length === 0
            width: parent.width
            busy: !store.installedKnown
            symbol: "checkmark.circle.fill"
            title: store.installedKnown ? qsTr("All Apps Are Up to Date") : qsTr("Checking for Updates…")
        }
        Repeater {
            model: page.pending
            AppRow {
                required property var modelData
                required property int index
                width: page.columnWidth
                app: modelData
                separator: index < page.pending.length - 1
                onOpenApp: id => page.open(id)
            }
        }
    }

    Column {
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        visible: page.installedApps.length > 0
        SectionHeader {
            width: parent.width
            text: qsTr("Installed")
        }
        AppGrid {
            width: parent.width
            apps: page.installedApps
            onOpenApp: id => page.open(id)
        }
    }

    Text {
        width: page.columnWidth
        visible: store.packageKitStatus !== ""
        text: store.packageKitStatus
        font: Tokens.calloutStyleFont
        color: Tokens.labelSecondary
        wrapMode: Text.Wrap
    }
}
