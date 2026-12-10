import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit

// Create / Work / Play / Develop, a single category, or search results: large title, the section's hero card when
// featured.json has one, then every matching app as AppRows in a reusing GridView.
GridView {
    id: page
    required property var router
    property string sectionId: ""
    property string query: ""
    readonly property bool searching: query !== ""
    readonly property var info: sectionId !== "" && store.catalogRevision >= 0 ? store.sectionInfo(sectionId) : ({})
    readonly property var apps: store.catalogRevision < 0 ? []
                                : searching ? store.search(query, Tokens.appStoreSearchLimit)
                                : store.section(sectionId, -1)
    readonly property real columnWidth: width - 2 * Tokens.appStoreContentMargin
    readonly property int cols: Math.max(1, Math.floor((columnWidth + Tokens.appStoreAppRowColumnGap)
                                                       / (Tokens.appStoreAppRowColumnMin + Tokens.appStoreAppRowColumnGap)))

    function open(id) { page.router.openPage("app:" + id) }
    // the catalog arrives after the page exists; a new model would otherwise leave the header scrolled out of view
    onAppsChanged: Qt.callLater(positionViewAtBeginning)

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    leftMargin: Tokens.appStoreContentMargin
    rightMargin: Tokens.appStoreContentMargin - Tokens.appStoreAppRowColumnGap   // cells carry the column gap
    bottomMargin: Tokens.appStoreScrollBottom
    cellWidth: Math.floor((columnWidth + Tokens.appStoreAppRowColumnGap) / cols)
    cellHeight: Tokens.appStoreAppRowHeight
    reuseItems: true
    model: apps
    C.ScrollBar.vertical: StoreScrollBar {}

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
        EmptyState {
            visible: page.apps.length === 0
            width: parent.width
            busy: store.loading
            symbol: "magnifyingglass"
            title: store.loading ? qsTr("Loading Apps…") : page.searching ? qsTr("No Results") : qsTr("No Apps")
            subtitle: page.searching && !store.loading ? qsTr("Try a new search.") : ""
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
            onOpenApp: id => page.open(id)
        }
    }
}
