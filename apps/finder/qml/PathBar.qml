import QtQuick
import ShelfKit
import ShelfFinder

// Path bar (View > Show Path Bar, Cmd+Option+P; ref -Finder-Search.png bottom): the location's folder chain with
// small icons and chevrons; click a crumb to go there, drop onto it to move/copy there.
Rectangle {
    id: pb
    required property var browser
    height: Tokens.finderPathBarHeight
    color: "transparent"   // the window is this colour, with round corners
    readonly property var crumbs: {
        if (!visible) return []   // not built anew at every step through folders
        const c = FileOps.pathChain(browser.location)
        // like Finder, start at the home folder when inside it
        const h = c.findIndex(x => x.isHome)
        return h > 0 ? c.slice(h) : c
    }
    Rectangle { width: parent.width; height: 1; color: Tokens.finderDivider }
    Flickable {
        id: scrolled
        Scroller { of: scrolled }
        anchors.fill: parent
        anchors.leftMargin: 10
        contentWidth: row.width
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: row
            height: pb.height
            spacing: 4
            Repeater {
                model: pb.crumbs
                Row {
                    required property var modelData
                    required property int index
                    height: pb.height
                    spacing: 4
                    SFSymbol {
                        visible: index > 0
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron.right"; pointSize: 7; color: Tokens.labelTertiary
                    }
                    FileIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        size: 14
                        isDir: true
                        path: modelData.path
                        url: modelData.url
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.name
                        font: Tokens.subheadlineStyleFont
                        color: Tokens.labelSecondary
                        TapHandler { onTapped: pb.browser.go(modelData.url) }
                    }
                }
            }
        }
    }
}
