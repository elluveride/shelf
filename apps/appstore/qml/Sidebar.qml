import QtQuick
import ShelfKit

// Golden Gate App Store sidebar (220 pt, edge to edge under the traffic lights): search field, then Discover,
// Create, Work, Play, Develop, Categories, Updates (badge = pending updates). Arcade has no Linux counterpart.
Rectangle {
    id: sidebar
    required property var window
    color: Tokens.appStoreSidebar
    topLeftRadius: Tokens.windowRadius
    bottomLeftRadius: Tokens.windowRadius

    readonly property var rows: [
        { id: "discover", title: qsTr("Discover"), symbol: "star" },
        { id: "create", title: qsTr("Create"), symbol: "paintbrush.pointed" },
        { id: "work", title: qsTr("Work"), symbol: "paperplane" },
        { id: "play", title: qsTr("Play"), symbol: "gamecontroller" },
        { id: "develop", title: qsTr("Develop"), symbol: "hammer" },
        { id: "categories", title: qsTr("Categories"), symbol: "square.grid.2x2" },
        { id: "updates", title: qsTr("Updates"), symbol: "arrow.down.square" }
    ]
    readonly property int updateCount: store.updateIds.length + (store.revision >= 0 && store.systemUpdate().id ? 1 : 0)

    function focusSearch() { field.forceActiveFocus(); field.selectAll() }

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

    Rectangle {
        id: search
        x: Tokens.appStoreSearchInset; y: Tokens.appStoreSearchTop
        width: parent.width - 2 * x; height: Tokens.appStoreSearchHeight
        radius: height / 2
        color: Tokens.appStoreSearchField
        border.width: Tokens.appStoreHairline
        border.color: field.activeFocus ? Tokens.accent : Tokens.appStoreSearchStroke
        SFSymbol {
            id: glass
            x: Tokens.appStoreSearchGlyphX; anchors.verticalCenter: parent.verticalCenter
            name: "magnifyingglass"; pointSize: Tokens.appStoreSearchGlyph; color: Tokens.labelSecondary
        }
        TextInput {
            id: field
            objectName: "searchField"
            x: glass.x + glass.width + Tokens.appStoreSearchTextGap
            width: parent.width - x - Tokens.appStoreSearchGlyphX
            anchors.verticalCenter: parent.verticalCenter
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight; selectedTextColor: color
            clip: true
            text: sidebar.window.query
            onTextEdited: sidebar.window.search(text)
            Keys.onEscapePressed: sidebar.window.search("")
            Keys.onReturnPressed: sidebar.window.search(text)
            Text {
                visible: field.text === ""
                text: qsTr("Search")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
        }
    }

    Column {
        y: Tokens.appStoreListTop
        width: parent.width
        Repeater {
            model: sidebar.rows
            Item {
                id: row
                required property var modelData
                readonly property bool selected: sidebar.window.sidebarItem === modelData.id
                width: sidebar.width
                height: Tokens.appStoreRowPitch
                Rectangle {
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
                    name: row.modelData.symbol
                    pointSize: Tokens.appStoreRowSymbol
                    color: Tokens.accent
                }
                Text {
                    x: Tokens.appStoreRowLabelX
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - Tokens.appStoreRowInset - (badge.visible ? badge.width + Tokens.appStoreRowInset : 0)
                    text: row.modelData.title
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
                HoverHandler { id: hover }
                MouseArea {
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
