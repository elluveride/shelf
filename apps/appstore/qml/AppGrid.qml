import QtQuick
import ShelfKit

// Apps laid out in columns of AppRows (as many columns as fit, at least appRowColumnMin pt wide each).
// For short lists inside a page; long lists use SectionPage's GridView.
Grid {
    id: grid
    property var apps: []
    property int maxRows: -1
    property bool showSource: false
    signal openApp(string id)

    readonly property int cols: Math.max(1, Math.floor((width + Tokens.appStoreAppRowColumnGap)
                                                       / (Tokens.appStoreAppRowColumnMin + Tokens.appStoreAppRowColumnGap)))
    readonly property real cellWidth: (width - (cols - 1) * Tokens.appStoreAppRowColumnGap) / cols
    readonly property int shown: maxRows > 0 ? Math.min(apps.length, maxRows * cols) : apps.length
    columns: cols
    columnSpacing: Tokens.appStoreAppRowColumnGap
    flow: Grid.TopToBottom
    rows: Math.ceil(shown / cols)

    Repeater {
        model: grid.apps.slice(0, grid.shown)
        AppRow {
            required property var modelData
            required property int index
            width: grid.cellWidth
            app: modelData
            showSource: grid.showSource
            separator: (index + 1) % grid.rows !== 0
            onOpenApp: id => grid.openApp(id)
        }
    }
}
