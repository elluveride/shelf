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
    readonly property var system: store.revision >= 0 ? store.systemUpdate() : ({})
    readonly property var aur: store.revision >= 0 ? store.aurUpdates() : []
    Component.onCompleted: { store.checkSystem(); store.checkAur() }
    readonly property bool anyIdle: {
        store.revision
        if (store.stateName("arch:system") === "update")
            return true
        for (const a of pending)
            if (store.stateName(a.id) === "update")
                return true
        return false
    }

    function open(id) { page.router.openPage("app:" + id) }

    Column {
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        visible: page.aur.length === 0 || page.pending.length > 0 || !!page.system.id || store.systemError !== ""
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
                visible: page.pending.length > 0 || !!page.system.id
                large: true
                label: qsTr("Update All")
                opacity: page.anyIdle ? 1 : Tokens.appStoreDisabledOpacity
                onClicked: store.updateAll()
            }
        }
        EmptyState {
            visible: page.pending.length === 0 && !page.system.id && page.aur.length === 0
            width: parent.width
            busy: !store.installedKnown || store.systemChecking || store.aurChecking
            symbol: "checkmark.circle.fill"
            title: store.installedKnown && !store.systemChecking && !store.aurChecking ? qsTr("All Apps Are Up to Date") : qsTr("Checking for Updates…")
        }
        AppRow {
            visible: !!page.system.id
            width: page.columnWidth
            app: page.system
            separator: page.pending.length > 0
        }
        Text {
            visible: store.systemError !== ""
            width: parent.width
            text: qsTr("Arch Linux couldn’t be checked for updates: %1").arg(store.systemError)
            textFormat: Text.PlainText
            font: Tokens.calloutStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap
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

    // not part of Update All: each shows first what changed in its build files
    Column {
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        visible: page.aur.length > 0 || store.aurCheckError !== ""
        SectionHeader {
            width: parent.width
            text: qsTr("AUR")
            action: qsTr("Show All")
            onActionClicked: page.router.openPage("aur")
        }
        Text {
            width: parent.width
            text: store.aurCheckError !== "" ? store.aurCheckError : qsTr("Updated one by one: you see first what changed in the build files.")
            textFormat: Text.PlainText
            font: Tokens.calloutStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap
        }
        Repeater {
            model: page.aur
            AppRow {
                required property var modelData
                required property int index
                width: page.columnWidth
                app: modelData
                separator: index < page.aur.length - 1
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
