import QtQuick
import ShelfKit

// Create / Work / Play / Develop, a single category, or search results: large title, the section's hero card when
// featured.json has one, then every matching app as AppRows in a reusing GridView.
GridView {
    id: page
    Scroller { of: page }
    required property var router
    property string sectionId: ""
    property string query: ""
    readonly property bool searching: query !== ""
    readonly property var info: sectionId !== "" && store.catalogRevision >= 0 ? store.sectionInfo(sectionId) : ({})
    readonly property var apps: store.catalogRevision < 0 ? []
                                : searching ? (store.aurRevision, store.search(query, Tokens.appStoreSearchLimit))
                                : store.section(sectionId, -1)
    readonly property real columnWidth: width - 2 * Tokens.appStoreContentMargin
    readonly property int cols: Math.max(1, Math.floor((columnWidth + Tokens.appStoreAppRowColumnGap)
                                                       / (Tokens.appStoreAppRowColumnMin + Tokens.appStoreAppRowColumnGap)))

    function open(id) { page.router.openPage("app:" + id) }
    // the catalog arrives after the page exists; a new model would otherwise leave the header scrolled out of view
    // (the AUR's results come later than the others: they are added below, and the view stays where it is)
    property string shownFor: "-"
    onAppsChanged: {
        const y = shownFor === query + sectionId && searching && contentY - originY > Tokens.appStoreTitleTop ? contentY : NaN
        shownFor = query + sectionId
        Qt.callLater(() => isNaN(y) ? positionViewAtBeginning() : contentY = y)
    }
    onQueryChanged: store.searchAur(query)

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    leftMargin: Tokens.appStoreContentMargin
    rightMargin: Tokens.appStoreContentMargin - Tokens.appStoreAppRowColumnGap   // cells carry the column gap
    bottomMargin: Tokens.appStoreScrollBottom
    cellWidth: Math.floor((columnWidth + Tokens.appStoreAppRowColumnGap) / cols)
    cellHeight: Tokens.appStoreAppRowHeight
    reuseItems: true
    model: apps

    header: Column {
        width: page.columnWidth
        spacing: Tokens.appStoreSectionGap
        topPadding: Tokens.appStoreTitleTop
        bottomPadding: Tokens.appStoreSectionTitleGap
        PageTitle {
            width: parent.width
            text: page.searching ? qsTr("Results for “%1”").arg(page.query) : (page.info.title || "")
        }
        HeroCard {
            visible: !page.searching && !!page.info.hero
            width: Math.min(Tokens.appStoreHeroWidth, parent.width)
            height: visible ? Tokens.appStoreHeroHeight : 0
            app: page.info.hero || ({})
            onOpenApp: id => page.open(id)
        }
        SectionHeader {
            visible: !page.searching && page.apps.length > 0 && !!page.info.hero
            width: parent.width
            text: page.info.kind === "section" ? qsTr("Top Apps") : ""
        }
        NoCatalog { id: noCatalog; width: parent.width; visible: needed && page.apps.length === 0 }
        EmptyState {
            visible: page.apps.length === 0 && !noCatalog.needed
            width: parent.width
            symbol: "magnifyingglass"
            title: page.searching ? qsTr("No Results") : qsTr("No Apps")
            subtitle: page.searching ? qsTr("Try a new search.") : ""
        }
        Text {
            visible: text !== ""
            width: parent.width
            text: !page.searching ? "" : store.aurSearching ? qsTr("Searching the AUR too…") : store.aurError !== "" ? store.aurError : ""
            textFormat: Text.PlainText
            font: Tokens.calloutStyleFont
            color: Tokens.labelSecondary
            wrapMode: Text.Wrap
        }
    }

    delegate: Item {
        id: cell
        required property var modelData
        required property int index
        width: page.cellWidth
        height: page.cellHeight
        AppRow {
            width: page.cellWidth - Tokens.appStoreAppRowColumnGap
            height: parent.height
            app: cell.modelData
            showSource: page.searching
            onOpenApp: id => page.open(id)
        }
    }
}
