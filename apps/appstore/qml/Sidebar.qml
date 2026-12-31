import QtQuick
import ShelfKit

// Golden Gate App Store sidebar (220 pt, edge to edge under the traffic lights): search field, then a section for each source:
// Flathub's Discover, Create, Work, Play, Develop, Categories; Arch's own packages and the AUR; Updates of all of them (badge =
// pending updates). Arcade has no Linux counterpart.
Rectangle {
    id: sidebar
    required property var window
    color: Tokens.appStoreSidebar
    topLeftRadius: Tokens.windowRadius
    bottomLeftRadius: Tokens.windowRadius

    readonly property var rows: [
        { header: qsTr("Flathub") },
        { id: "discover", title: qsTr("Discover"), symbol: "star" },
        { id: "create", title: qsTr("Create"), symbol: "paintbrush.pointed" },
        { id: "work", title: qsTr("Work"), symbol: "paperplane" },
        { id: "play", title: qsTr("Play"), symbol: "gamecontroller" },
        { id: "develop", title: qsTr("Develop"), symbol: "hammer" },
        { id: "categories", title: qsTr("Categories"), symbol: "square.grid.2x2" },
        { header: qsTr("Arch Linux") },
        { id: "arch", title: qsTr("Arch Packages"), symbol: "shippingbox" },
        { id: "aur", title: qsTr("AUR"), symbol: "person.2" },
        { header: "" },
        { id: "updates", title: qsTr("Updates"), symbol: "arrow.down.square" }
    ]
    readonly property int updateCount: store.updateIds.length + (store.revision >= 0 && store.systemUpdate().id ? 1 : 0) + (store.revision >= 0 ? store.aurUpdateIds().length : 0)

    function focusSearch() { field.focusField() }

    WindowDragArea {
        window: sidebar.window
        zoomOnDoubleClick: false
        width: parent.width; height: Tokens.appStoreSearchTop
    }
    TrafficLights {
        x: Tokens.appStoreTrafficCenter - Tokens.trafficLightFirstCenterX
        y: Tokens.appStoreTrafficCenter - Tokens.trafficLightDiameter / 2
        active: sidebar.window.active
        onCloseClicked: sidebar.window.close()
        onMinimizeClicked: sidebar.window.showMinimized()
        // green light: full screen in its own Space; Option-click zooms (macOS)
        onZoomClicked: (option) => option ? (sidebar.window.visibility === Window.Maximized ? sidebar.window.showNormal()
                                                                                             : sidebar.window.showMaximized())
                                          : (sidebar.window.visibility === Window.FullScreen ? sidebar.window.showNormal()
                                                                                              : sidebar.window.showFullScreen())
    }

    SearchField {
        id: field
        x: Tokens.appStoreSearchInset; y: Tokens.appStoreSearchTop
        width: parent.width - 2 * x
        text: sidebar.window.query
        onEdited: text => sidebar.window.search(text)
    }

    Column {
        y: Tokens.appStoreListTop
        width: parent.width
        Repeater {
            model: sidebar.rows
            Item {
                id: row
                required property var modelData
                readonly property bool heading: modelData.header !== undefined
                readonly property bool selected: !heading && sidebar.window.sidebarItem === modelData.id
                width: sidebar.width
                height: !heading ? Tokens.appStoreRowPitch : modelData.header !== "" ? Tokens.appStoreSidebarHeaderHeight : Tokens.appStoreSidebarSectionGap
                Accessible.role: heading ? Accessible.StaticText : Accessible.Button
                Accessible.name: heading ? modelData.header : modelData.title
                Accessible.onPressAction: if (!heading) sidebar.window.openPage(modelData.id)
                Text {
                    visible: row.heading
                    x: 2 * Tokens.appStoreRowInset
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Tokens.appStoreInfoCaptionGap
                    text: row.modelData.header || ""
                    font: Tokens.subheadlineStyleEmphasizedFont
                    color: Tokens.labelSecondary
                }
                Rectangle {
                    visible: !row.heading
                    x: Tokens.appStoreRowInset
                    width: parent.width - 2 * x
                    height: Tokens.appStoreRowHeight
                    anchors.verticalCenter: parent.verticalCenter
                    radius: Tokens.appStoreRowRadius
                    color: row.selected ? Tokens.appStoreSidebarSelection
                         : hover.hovered ? Tokens.appStoreSidebarHover : "transparent"
                }
                SFSymbol {
                    x: Tokens.appStoreRowSymbolCenterX - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !row.heading
                    name: row.modelData.symbol || ""
                    pointSize: Tokens.appStoreRowSymbol
                    color: Tokens.accent
                }
                Text {
                    x: Tokens.appStoreRowLabelX
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - Tokens.appStoreRowInset - (badge.visible ? badge.width + Tokens.appStoreRowInset : 0)
                    text: row.modelData.title || ""
                    font: row.selected ? Tokens.emphasizedFont : Tokens.bodyFont
                    color: Tokens.labelPrimary
                    elide: Text.ElideRight
                }
                Rectangle {
                    id: badge
                    visible: row.modelData.id === "updates" && sidebar.updateCount > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 2 * Tokens.appStoreRowInset
                    anchors.verticalCenter: parent.verticalCenter
                    height: Tokens.appStoreBadgeSize
                    width: Math.max(height, badgeText.implicitWidth + height / 2)
                    radius: height / 2
                    color: Tokens.appStoreBadge
                    Text {
                        id: badgeText
                        anchors.centerIn: parent
                        text: sidebar.updateCount
                        font: Tokens.caption2StyleEmphasizedFont
                        color: Tokens.appStoreBadgeText
                    }
                }
                HoverHandler { id: hover; enabled: !row.heading }
                MouseArea {
                    enabled: !row.heading
                    anchors.fill: parent
                    onClicked: sidebar.window.openPage(row.modelData.id)
                }
            }
        }
    }

    // catalog status at the bottom, where macOS shows the account
    Text {
        x: Tokens.appStoreRowInset * 2
        width: parent.width - 2 * x
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Tokens.appStoreSidebarFooter
        text: store.refreshing ? qsTr("Updating catalog…")
              : store.loading ? qsTr("Loading catalog…")
              : store.appCount > 0 ? qsTr("%1 apps").arg(store.appCount) : ""
        font: Tokens.calloutStyleFont
        color: Tokens.labelSecondary
        elide: Text.ElideRight
    }
}
