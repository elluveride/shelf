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
    // A chain wider than the window: every name gets the same share and an ellipsis, short ones stay whole
    FontMetrics { id: metrics; font: Tokens.subheadlineStyleFont }
    readonly property real nameWidth: {
        const gear = crumbs.length * (14 + 4 + 4 + 12), room = scrolled.width - gear - 10
        const all = crumbs.map(c => Math.ceil(metrics.advanceWidth(c.name)) + 1).sort((a, b) => a - b)
        if (all.reduce((sum, w) => sum + w, 0) <= room) return Infinity
        let left = room
        for (let i = 0; i < all.length; ++i) {
            const share = left / (all.length - i)
            if (all[i] > share) return Math.max(24, share)
            left -= all[i]
        }
        return Infinity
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
                        width: Math.min(implicitWidth, pb.nameWidth)
                        elide: Text.ElideMiddle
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
