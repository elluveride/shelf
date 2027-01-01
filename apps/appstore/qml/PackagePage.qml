import QtQuick
import ShelfKit

// "Arch Packages" and "AUR": each its own page with a search, what of it is installed, and its updates.
Item {
    id: page
    readonly property alias contentY: list.contentY      // for the toolbar
    readonly property alias originY: list.originY
    required property var router
    property string source: "arch"
    readonly property bool aur: source === "aur"
    property string tab: "browse"
    property string text: ""
    readonly property string status: aur ? store.aurStatus : store.packageKitStatus
    readonly property var updates: store.revision < 0 ? [] : aur ? store.aurUpdates() : store.systemUpdate().id ? [store.systemUpdate()] : []
    // only the open tab is asked for; a job's progress mustn't build these lists anew
    readonly property string installedKey: store.revision >= 0 && tab === "installed" ? JSON.stringify(aur ? store.aurInstalled() : store.archInstalled()) : "[]"
    readonly property string updatesKey: tab === "updates" ? JSON.stringify(updates) : "[]"
    readonly property var apps: tab === "updates" ? JSON.parse(updatesKey)
                                : tab === "installed" ? JSON.parse(installedKey).filter(a => text === "" || a.name.toLowerCase().includes(text.trim().toLowerCase()))
                                : store.catalogRevision < 0 || store.aurRevision < 0 ? []
                                : aur ? (text.trim() === store.aurQuery ? store.aurResults() : [])
                                : text.trim() !== "" ? store.archSearch(text) : store.archApps()
    readonly property bool busy: tab === "updates" ? (aur ? store.aurChecking : store.systemChecking) : tab === "browse" && aur && store.aurSearching
    readonly property string error: tab === "updates" ? (aur ? store.aurCheckError : store.systemError) : tab === "browse" && aur ? store.aurError : ""
    readonly property real columnWidth: width - 2 * Tokens.appStoreContentMargin
    readonly property int cols: Math.max(1, Math.floor((columnWidth + Tokens.appStoreAppRowColumnGap) / (Tokens.appStoreAppRowColumnMin + Tokens.appStoreAppRowColumnGap)))

    function check(now) { aur ? store.checkAur(now) : store.checkSystem(now) }
    onTabChanged: if (tab !== "browse") check(false)
    onTextChanged: if (aur && tab === "browse") store.searchAur(text)
    onAppsChanged: Qt.callLater(list.positionViewAtBeginning)
    Component.onCompleted: { if (aur && store.aurQuery !== "") text = store.aurQuery; if (aur) check(false) }

    GridView {
        id: list
        Scroller { of: list }
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        leftMargin: Tokens.appStoreContentMargin
        rightMargin: Tokens.appStoreContentMargin - Tokens.appStoreAppRowColumnGap
        bottomMargin: Tokens.appStoreScrollBottom
        cellWidth: Math.floor((page.columnWidth + Tokens.appStoreAppRowColumnGap) / page.cols)
        cellHeight: Tokens.appStoreAppRowHeight
        reuseItems: true
        model: page.apps

        header: Item { width: page.columnWidth; height: head.height }
        delegate: Item {
            id: cell
            required property var modelData
            width: list.cellWidth
            height: list.cellHeight
            AppRow {
                width: list.cellWidth - Tokens.appStoreAppRowColumnGap
                height: parent.height
                app: cell.modelData
                onOpenApp: id => { if (id !== "arch:system") page.router.openPage("app:" + id) }
            }
        }
    }
    // It scrolls with the list but isn't inside it: a view gives its current row the focus whenever the list changes, and the search
    // field would lose it after the first letter.
    Column {
        id: head
        x: Tokens.appStoreContentMargin
        y: list.originY - list.contentY
        width: page.columnWidth
        spacing: Tokens.appStoreSectionTitleGap
        topPadding: Tokens.appStoreTitleTop
        bottomPadding: Tokens.appStoreSectionTitleGap
        PageTitle { width: parent.width; text: page.aur ? qsTr("AUR") : qsTr("Arch Packages") }
        Text {
            width: Math.min(parent.width, Tokens.appStoreDescriptionWidth)
            text: page.aur ? qsTr("The Arch User Repository: build files that anybody can publish and nobody checks. The App Store shows them to you, builds the package on this computer and installs it.")
                           : qsTr("Everything in Arch Linux’s own repositories, with apps and command line tools. Installing one brings the whole system up to date.")
            font: Tokens.bodyStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap
        }
        Flow {
            width: parent.width
            spacing: Tokens.appStoreAppRowGap
            Segmented {
                width: Tokens.appStoreSegmentsWidth
                height: Tokens.appStoreSearchHeight
                value: page.tab
                segments: [{ value: "browse", text: qsTr("Browse") }, { value: "installed", text: qsTr("Installed") },
                           { value: "updates", text: page.updates.length > 0 ? qsTr("Updates (%1)").arg(page.aur ? page.updates.length : page.updates[0].count) : qsTr("Updates") }]
                onActivated: value => page.tab = value
            }
            SearchField {
                visible: page.tab !== "updates"
                width: Tokens.appStoreFilterWidth
                name: "packageSearch"
                text: page.text
                placeholder: page.tab === "installed" ? qsTr("Search Installed") : page.aur ? qsTr("Search the AUR") : qsTr("Search Arch Packages")
                onEdited: text => page.text = text
            }
            GetButton {
                visible: page.tab === "updates"
                large: true
                label: page.busy ? "" : qsTr("Check Now")
                busyOverride: page.busy
                onClicked: page.check(true)
            }
        }
        EmptyState {
            visible: page.apps.length === 0
            width: parent.width
            busy: page.busy
            symbol: page.status !== "" || page.error !== "" ? "exclamationmark.triangle.fill" : page.tab === "updates" ? "checkmark.circle.fill" : page.aur ? "shippingbox" : "magnifyingglass"
            title: page.status !== "" ? qsTr("Not Available")
                 : page.busy ? (page.tab === "updates" ? qsTr("Checking for Updates…") : qsTr("Searching…"))
                 : page.error !== "" ? (page.tab === "updates" ? qsTr("Updates Couldn’t Be Checked") : qsTr("The AUR Can’t Be Searched"))
                 : page.tab === "updates" ? qsTr("Everything Is Up to Date")
                 : page.tab === "installed" && page.text === "" ? qsTr("Nothing Installed")
                 : page.text.trim() === "" ? (page.aur ? qsTr("Search the AUR") : qsTr("No Package Lists")) : page.text.trim().length < 2 ? qsTr("Keep Typing") : qsTr("No Results")
            subtitle: page.status !== "" ? page.status : page.busy ? "" : page.error !== "" ? page.error
                 : page.tab === "browse" && page.text.trim() === "" ? (page.aur ? qsTr("Type a name, for example of a program that Flathub and Arch don’t have.") : qsTr("Update the system to fetch them.")) : ""
        }
        Text {
            visible: page.tab === "updates" && page.apps.length > 0
            width: Math.min(parent.width, Tokens.appStoreDescriptionWidth)
            text: page.aur ? qsTr("Each update shows first what changed in its build files. Neither Software Update in System Settings nor shelf-update updates packages from the AUR.")
                           : qsTr("Arch is always updated as a whole.")
            font: Tokens.calloutStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap
        }
    }
}
