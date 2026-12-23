import QtQuick
import ShelfKit

// Categories: a grid of tiles (tinted symbol square + name + app count); a tile opens that category.
Page {
    id: page
    title: qsTr("Categories")
    readonly property var cats: store.catalogRevision >= 0 ? store.categories() : []
    readonly property int cols: Math.max(1, Math.floor((page.columnWidth + Tokens.appStoreAppRowColumnGap)
                                                       / (Tokens.appStoreCategoryTileMin + Tokens.appStoreAppRowColumnGap)))
    readonly property var tints: ({
        "Pink": Tokens.appStoreCategoryPink, "Indigo": Tokens.appStoreCategoryIndigo,
        "Orange": Tokens.appStoreCategoryOrange, "Red": Tokens.appStoreCategoryRed,
        "Purple": Tokens.appStoreCategoryPurple, "Cyan": Tokens.appStoreCategoryCyan,
        "Blue": Tokens.appStoreCategoryBlue, "Green": Tokens.appStoreCategoryGreen, "Grey": Tokens.appStoreCategoryGrey
    })

    NoCatalog { id: noCatalog; width: page.columnWidth }
    Grid {
        visible: !noCatalog.needed
        width: page.columnWidth
        columns: page.cols
        columnSpacing: Tokens.appStoreAppRowColumnGap
        rowSpacing: Tokens.appStoreAppRowColumnGap
        Repeater {
            model: page.cats
            Rectangle {
                id: tile
                required property var modelData
                width: (page.columnWidth - (page.cols - 1) * Tokens.appStoreAppRowColumnGap) / page.cols
                height: Tokens.appStoreCategoryTileHeight
                radius: Tokens.appStoreCategoryTileRadius
                color: press.pressed ? Tokens.appStoreCardPressed : Tokens.appStoreCard
                MouseArea {
                    id: press
                    anchors.fill: parent
                    onClicked: page.router.openPage("category:" + tile.modelData.id)
                }
                Rectangle {
                    id: badge
                    x: (parent.height - height) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.appStoreCategoryTileIcon; height: width
                    radius: Tokens.appStoreCategoryTileIconRadius
                    color: page.tints[tile.modelData.tint] || Tokens.appStoreCategoryBlue
                    SFSymbol {
                        anchors.centerIn: parent
                        name: tile.modelData.symbol
                        pointSize: Tokens.appStoreCategoryTileGlyph
                        color: Tokens.appStoreHeroText
                    }
                }
                Column {
                    anchors.left: badge.right
                    anchors.leftMargin: Tokens.appStoreAppRowGap
                    anchors.right: parent.right
                    anchors.rightMargin: Tokens.appStoreAppRowGap
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        width: parent.width
                        text: tile.modelData.title
                        font: Tokens.emphasizedFont
                        color: Tokens.labelPrimary
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: tile.modelData.count === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(tile.modelData.count)
                        font: Tokens.calloutStyleFont
                        color: Tokens.labelSecondary
                    }
                }
            }
        }
    }
}
