import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit

// Scrolling page body shared by Discover, Updates, Categories and the product page: a Flickable whose content is a
// Column inset by the content margin, with the large title on top.
Flickable {
    id: page
    required property var router
    property string title: ""
    property bool showTitle: true
    default property alias content: column.data
    readonly property real columnWidth: column.width

    contentWidth: width
    contentHeight: column.y + column.height + Tokens.appStoreScrollBottom
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    C.ScrollBar.vertical: StoreScrollBar {}

    Column {
        id: column
        x: Tokens.appStoreContentMargin
        y: page.showTitle ? Tokens.appStoreTitleTop : Tokens.appStoreProductTop
        width: page.width - 2 * Tokens.appStoreContentMargin
        spacing: Tokens.appStoreSectionGap
        PageTitle {
            visible: page.showTitle
            text: page.title
            width: parent.width
        }
    }
}
