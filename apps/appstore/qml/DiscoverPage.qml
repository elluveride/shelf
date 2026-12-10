import QtQuick
import ShelfKit

// Discover: hero carousel (the next card peeks in at the right edge), story cards, then curated shelves of apps.
Page {
    id: page
    title: qsTr("Discover")
    readonly property var featured: store.catalogRevision >= 0 ? store.featured() : ({})
    readonly property var heroes: featured.heroes || []
    readonly property var stories: featured.stories || []
    readonly property var shelves: featured.shelves || []
    readonly property real cardWidth: Math.min(Tokens.appStoreHeroWidth, page.columnWidth)

    function open(id) { page.router.openPage("app:" + id) }

    // Carousels page with arrow buttons (vertical wheel keeps scrolling the page, like the App Store)
    component Arrow: Rectangle {
        id: arrow
        property ListView list
        property int step: 1
        readonly property bool can: step < 0 ? list.currentIndex > 0 : list.currentIndex < list.count - 1
        visible: can && list.count > 1
        width: Tokens.appStoreCarouselButton; height: width; radius: width / 2
        color: Tokens.appStoreCarouselButtonFill
        anchors.verticalCenter: list.verticalCenter
        SFSymbol {
            anchors.centerIn: parent
            name: arrow.step < 0 ? "chevron.left" : "chevron.right"
            pointSize: Tokens.appStoreBackGlyph
            color: Tokens.labelPrimary
        }
        MouseArea {
            anchors.fill: parent
            onClicked: arrow.list.currentIndex = Math.max(0, Math.min(arrow.list.count - 1, arrow.list.currentIndex + arrow.step))
        }
    }

    EmptyState {
        visible: page.heroes.length === 0 && page.shelves.length === 0
        width: page.columnWidth
        busy: store.loading || store.refreshing
        symbol: "app.store"
        title: busy ? qsTr("Loading Apps…") : qsTr("No Apps Available")
        subtitle: busy ? "" : qsTr("Flathub's app catalog hasn't been downloaded yet. Connect to the internet and reopen App Store.")
    }

    Item {
        width: page.columnWidth
        height: Tokens.appStoreHeroHeight
        visible: heroList.count > 0
        ListView {
            id: heroList
            visible: count > 0
            width: page.width - Tokens.appStoreContentMargin   // runs to the window edge so the next card peeks in
            height: Tokens.appStoreHeroHeight
            orientation: ListView.Horizontal
            spacing: Tokens.appStoreHeroGap
            interactive: false
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: Tokens.appStoreCarouselMs
            preferredHighlightBegin: 0
            preferredHighlightEnd: page.cardWidth
            model: page.heroes
            delegate: HeroCard {
                required property var modelData
                width: page.cardWidth
                height: heroList.height
                app: modelData
                onOpenApp: id => page.open(id)
            }
        }
        Arrow { list: heroList; step: -1; x: -width / 2 }
        Arrow { list: heroList; step: 1; x: page.cardWidth - width / 2 }
    }

    Item {
        width: page.columnWidth
        height: Tokens.appStoreStoryHeight
        visible: storyList.count > 0
        ListView {
            id: storyList
            visible: count > 0
            width: page.width - Tokens.appStoreContentMargin
            height: Tokens.appStoreStoryHeight
            orientation: ListView.Horizontal
            spacing: Tokens.appStoreHeroGap
            interactive: false
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: Tokens.appStoreCarouselMs
            preferredHighlightBegin: 0
            preferredHighlightEnd: (page.cardWidth - Tokens.appStoreHeroGap) / 2
            model: page.stories
            delegate: StoryCard {
                required property var modelData
                width: (page.cardWidth - Tokens.appStoreHeroGap) / 2
                height: storyList.height
                app: modelData
                onOpenApp: id => page.open(id)
            }
        }
        Arrow { list: storyList; step: -1; x: -width / 2 }
        Arrow { list: storyList; step: 1; x: page.cardWidth - width / 2 }
    }

    Repeater {
        model: page.shelves
        Column {
            id: shelf
            required property var modelData
            width: page.columnWidth
            spacing: Tokens.appStoreSectionTitleGap
            SectionHeader {
                width: parent.width
                text: shelf.modelData.title
                action: shelf.modelData.section ? qsTr("See All") : ""
                onActionClicked: page.router.openPage(shelf.modelData.section)
            }
            AppGrid {
                width: parent.width
                apps: shelf.modelData.apps
                maxRows: 3
                onOpenApp: id => page.open(id)
            }
        }
    }
}
