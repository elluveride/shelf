import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfShell

// Apps (ex-Launchpad, IDEA.md 5.7), Golden Gate style (SPEC-spotlight-apps.md 2): the Spotlight pill (App Store
// glyph, "Applications" placeholder, "•••") over one 843 x 519.5 glass panel. No full-screen dim: the desktop stays
// visible. The panel holds a row of category tabs, then unlabelled recents, a divider and every app A-Z in a
// 7-column grid. Opening a category turns it into a token in the pill; typing filters into the same grid.
Window {
    id: av
    property bool live: true   // OnDemand: complete and allowed to open
    width: screen ? screen.width : 1440
    height: screen ? screen.height : 900
    color: "transparent"
    title: "shelf-apps"
    visible: false

    property string openCategory: ""
    readonly property string query: pill.text
    // computed when the view opens, not at shell startup
    readonly property var apps: {
        AppsModel.count
        if (!ShellState.appsOpen && !ShellState.appsTracking) return []
        return AppsModel.all().slice().sort((a, b) => a.name.localeCompare(b.name))
    }
    readonly property var categoryOrder: ["Utilities", "Productivity & Finance", "Creativity", "Information & Reading", "Social",
                                          "Entertainment", "Developer Tools", "Education", "Games", "Other"]
    readonly property var categories: {
        const by = {}
        for (const a of apps) (by[a.category] = by[a.category] || []).push(a)
        return categoryOrder.filter((c) => by[c]).map((c) => ({ name: c, apps: by[c] }))
    }
    readonly property var recents: {
        const out = []
        for (const wl of WindowTracker.appsByRecency) {
            const a = AppsModel.forAppId(wl)
            if (a.appId && apps.some((o) => o.appId === a.appId)) out.push(apps.find((o) => o.appId === a.appId))
        }
        for (const a of apps) if (out.length < Tokens.appsColumns && !out.some((o) => o.appId === a.appId)) out.push(a)
        return out.slice(0, Tokens.appsColumns)
    }
    // the flat grid shown for a query or an open category (null = the default tabs + recents + A-Z layout)
    readonly property var filtered: {
        if (query.trim() !== "") {
            const pool = openCategory ? new Set(((categories.find((c) => c.name === openCategory) || { apps: [] }).apps).map((a) => a.appId))
                                      : new Set(apps.map((a) => a.appId))
            return AppsModel.search(query, 60).filter((r) => pool.has(r.appId))
        }
        if (openCategory) return (categories.find((c) => c.name === openCategory) || { apps: [] }).apps
        return null
    }

    readonly property bool asList: ShellSettings.appsView === "list"
    onAsListChanged: grid.contentY = 0
    // "•••": Apple's has Grid, List and Show iPhone Apps, which Shelf has none of
    function viewMenu(x, y) {
        ShellState.openContextMenu([{ text: "Grid", checked: !asList, action: "apps-view:grid" }, { text: "List", checked: asList, action: "apps-view:list" }], x, y, false, true)
    }

    readonly property real blockTop: Math.round(height * Tokens.appsTopFraction)
    property var dock: null   // the Dock of the same display
    // Apple's height where there is room for it; on a low screen it ends above the Dock, as Spotlight does
    readonly property real panelHeight: Math.min(Tokens.appsPanelHeight, height - (dock && dock.edge === "bottom" ? dock.zone : 0) - Tokens.spotlightPreviewScreenMargin - panel.y)

    Component.onCompleted: {
        LayerShell.configure(av, "shelf-apps", ["top", "bottom", "left", "right"], -1, "overlay", "exclusive")
        visible = Qt.binding(() => motion.shown)
    }
    // pill and panel come in as one group like Spotlight, a little too large and settling down; the glass follows
    PanelMotion {
        id: motion
        window: av
        target: content
        open: av.live && ShellState.appsOpen
        center: true
        origin: Qt.point(av.width / 2, av.blockTop + (Tokens.spotlightHeight + Tokens.spotlightPanelGap + av.panelHeight) / 2)
        tracking: av.live && ShellState.appsTracking          // thumb + three fingers pinch, 1:1 (IDEA.md 5.11)
        trackProgress: ShellState.appsProgress
        onOpenChanged: if (open) av.opened()
    }
    onVisibleChanged: if (visible) syncBlur()
    function opened() {
        pill.text = ""
        openCategory = ""
        pill.field.forceActiveFocus()
        grid.contentY = 0
        syncBlur()
        Qt.callLater(() => {   // harness / D-Bus: open straight into a category (case-insensitive prefix)
            const want = ShellState.appsCategory.toLowerCase().replace(/[-_]/g, " ")
            if (want) {
                const hit = categories.find((c) => c.name.toLowerCase().startsWith(want))
                if (hit) openCategory = hit.name
                ShellState.appsCategory = ""
            }
        })
    }
    onOpenCategoryChanged: grid.contentY = 0
    onQueryChanged: grid.contentY = 0
    function syncBlur() {
        LayerShell.setBlurRects(av, [Qt.rect(pill.x, pill.y, pill.width, pill.height),
                                     Qt.rect(panel.x, panel.y, panel.width, panel.height)])
    }
    onWidthChanged: syncBlur()
    onHeightChanged: syncBlur()

    // launch first: the activation token asks with this surface, which closing would unmap
    function launch(id) { AppsModel.launch(id); ShellState.appsOpen = false }

    function appMenu(app, x, y) {
        const pinned = ShellSettings.isPinned(app.appId)
        ShellState.openContextMenu([
            { text: "Open", action: "launch:" + app.appId },
            { separator: true },
            { text: pinned ? "Remove from Dock" : "Keep in Dock", action: (pinned ? "unpin:" : "pin:") + app.appId },
            { text: "Show in Finder", action: "reveal-app:" + app.appId },
            { separator: true },
            { text: "Move to Trash", action: "uninstall:" + app.appId } ], x, y, false, true)
    }

    MouseArea { anchors.fill: parent; onClicked: ShellState.appsOpen = false }

    Item {
        id: content
        anchors.fill: parent

        SearchPill {
            id: pill
            x: Math.round((av.width - width) / 2)
            y: av.blockTop
            z: 1   // its shadow falls on the panel
            soft: motion.soft
            glyph: "app.store"
            placeholder: "Applications"
            placeholderColor: Qt.rgba(1, 1, 1, Tokens.appsPlaceholderAlpha)
            token: av.openCategory
            trailing: "ellipsis"
            onMoreClicked: (x, y) => av.viewMenu(x, y)
            onKeyPressed: (e) => {
                if (e.key === Qt.Key_Escape) {
                    if (pill.text) pill.text = ""
                    else if (av.openCategory) av.openCategory = ""
                    else ShellState.appsOpen = false
                    e.accepted = true
                } else if (e.key === Qt.Key_Backspace && !pill.text && av.openCategory) {
                    av.openCategory = ""
                    e.accepted = true
                } else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                    const list = av.filtered || []
                    if (list.length) av.launch(list[0].appId)
                    e.accepted = true
                }
            }
        }

        GlassPanel {
            id: panel
            x: Math.round((av.width - width) / 2)
            y: pill.y + pill.height + Tokens.spotlightPanelGap
            width: Tokens.appsPanelWidth
            height: av.panelHeight
            onHeightChanged: av.syncBlur()
            radius: Tokens.spotlightPanelRadius
            MouseArea { anchors.fill: parent }

            Flickable {
                id: grid
                Scroller { of: grid }
                anchors.fill: parent
                clip: true
                layer.enabled: motion.soft > 0
                layer.mipmap: true
                layer.effect: SoftBlur { radius: motion.soft * Tokens.centerPanelBlurRadius }
                contentWidth: width
                readonly property real listTop: av.filtered ? Tokens.appsListFilteredTop : Tokens.appsListTop
                contentHeight: av.asList ? listTop + Tokens.appsListFilteredTop + (av.filtered || av.apps).length * Tokens.appsListRowHeight
                             : av.filtered ? Tokens.appsCategoryIconTop + Math.ceil(av.filtered.length / Tokens.appsColumns) * Tokens.appsRowPitch
                                           : Tokens.appsSecondIconTop + Math.ceil(av.apps.length / Tokens.appsColumns) * Tokens.appsRowPitch
                boundsBehavior: Flickable.StopAtBounds
                readonly property real artInset: (Tokens.appsIcon - Tokens.appsIconArt) / 2
                function cellX(i) { return panel.width / 2 + (i % Tokens.appsColumns - (Tokens.appsColumns - 1) / 2) * Tokens.appsColumnPitch - Tokens.appsColumnPitch / 2 }

                // ---- default: category tabs, recents, divider, A-Z
                Flickable {
                    id: tabs
                    Scroller { of: tabs; bars: false }
                    visible: !av.filtered
                    x: Tokens.appsTabInset; y: Tokens.appsTabTop
                    width: panel.width - 2 * Tokens.appsTabInset
                    height: Tokens.appsTabHeight
                    contentWidth: tabRow.width
                    interactive: contentWidth > width
                    clip: contentWidth > width
                    Row {
                        id: tabRow
                        spacing: Tokens.appsTabGap
                        Repeater {
                            model: av.categories
                            Rectangle {
                                required property var modelData
                                width: tabText.implicitWidth + 2 * Tokens.appsTabPadding
                                height: Tokens.appsTabHeight
                                radius: height / 2
                                color: Qt.rgba(1, 1, 1, tabMa.pressed ? Tokens.appsTabFillAlpha + 0.08 : Tokens.appsTabFillAlpha)
                                Text {
                                    id: tabText
                                    anchors.centerIn: parent
                                    text: parent.modelData.name
                                    font: Tokens.title3StyleFont
                                    color: "white"
                                }
                                MouseArea { id: tabMa; anchors.fill: parent; onClicked: { av.openCategory = parent.modelData.name; pill.field.forceActiveFocus() } }
                            }
                        }
                    }
                }
                Repeater {
                    model: av.filtered || av.asList ? [] : av.recents
                    AppCell {
                        required property var modelData
                        required property int index
                        app: modelData
                        x: grid.cellX(index)
                        y: Tokens.appsFirstIconTop - grid.artInset
                        onActivated: av.launch(modelData.appId)
                        onMenuRequested: (mx, my) => av.appMenu(modelData, mx, my)
                    }
                }
                Repeater {
                    model: av.asList ? av.filtered || av.apps : []
                    AppRow {
                        required property var modelData
                        required property int index
                        app: modelData
                        showCategory: av.openCategory === ""
                        x: Tokens.appsListInset
                        y: grid.listTop + index * height
                        width: panel.width - 2 * Tokens.appsListInset
                        onActivated: av.launch(modelData.appId)
                        onMenuRequested: (mx, my) => av.appMenu(modelData, mx, my)
                    }
                }
                Rectangle {
                    visible: !av.filtered && !av.asList
                    x: Tokens.appsDividerInset; y: Tokens.appsDividerY
                    width: panel.width - 2 * Tokens.appsDividerInset; height: 1
                    color: Qt.rgba(1, 1, 1, Tokens.appsDividerAlpha)
                }
                Repeater {
                    model: av.asList ? [] : av.filtered || av.apps
                    AppCell {
                        required property var modelData
                        required property int index
                        app: modelData
                        x: grid.cellX(index)
                        y: (av.filtered ? Tokens.appsCategoryIconTop : Tokens.appsSecondIconTop) - grid.artInset
                           + Math.floor(index / Tokens.appsColumns) * Tokens.appsRowPitch
                        onActivated: av.launch(modelData.appId)
                        onMenuRequested: (mx, my) => av.appMenu(modelData, mx, my)
                    }
                }
            }
            Text {
                anchors.centerIn: parent
                visible: av.query.trim() !== "" && av.filtered && av.filtered.length === 0
                text: "No Results"
                font: Tokens.title2StyleFont
                color: Qt.rgba(1, 1, 1, 0.6)
            }
        }
    }
}
