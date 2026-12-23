import QtQuick
import ShelfKit

// Tab bar under the toolbar once a window has 2+ tabs (ref: Home-Folder.png, a 28 pt grey track with the active
// tab as a white pill, a round "+" at the right).
Item {
    id: tb
    required property var window
    height: Tokens.finderTabBarHeight
    readonly property real trackWidth: width - 2 * Tokens.finderTabBarInset - Tokens.finderTabPlus - Tokens.finderTabBarInset / 2

    Rectangle {
        id: track
        x: Tokens.finderTabBarInset
        width: tb.trackWidth; height: parent.height
        radius: height / 2
        color: Tokens.finderTabBar
        border.width: 1
        border.color: Tokens.finderTabBarStroke
        Repeater {
            model: tb.window.tabs.length
            Item {
                id: tab
                required property int index
                readonly property bool active: index === tb.window.currentTab
                readonly property var b: tb.window.tabs[index]
                readonly property real home: index * track.width / tb.window.tabs.length
                x: home
                z: drag.active ? 1 : 0
                // dragged along the bar it takes another place; dragged out of the bar it becomes a window
                property real shift: 0
                readonly property bool torn: drag.active && Math.abs(drag.activeTranslation.y) > Tokens.finderTabTear
                opacity: torn ? Tokens.settingsDisabledOpacity : 1
                transform: Translate { x: tab.shift }
                DragHandler {
                    id: drag
                    target: null
                    property bool out: false   // activeTranslation is zero again once the drag has ended
                    onActiveTranslationChanged: if (active) {
                        tab.shift = Math.max(-tab.home, Math.min(track.width - tab.width - tab.home, activeTranslation.x))
                        out = Math.abs(activeTranslation.y) > Tokens.finderTabTear
                    }
                    onActiveChanged: {
                        if (active) { out = false; tb.window.currentTab = tab.index; return }
                        const to = Math.max(0, Math.min(tb.window.tabs.length - 1, Math.round((tab.home + tab.shift) / tab.width)))
                        const i = tab.index
                        tab.shift = 0
                        if (out) Qt.callLater(tb.window.tearOff, i)
                        else if (to !== i) tb.window.moveTab(i, to)
                    }
                }
                DropArea {   // files over a tab: it comes forward; dropped on it, they go to its folder
                    id: tabDrop
                    anchors.fill: parent
                    keys: ["text/uri-list"]
                    onContainsDragChanged: if (containsDrag && !tab.active) spring.restart(); else spring.stop()
                    onDropped: (d) => { if (tab.b) tab.b.dropOnto(d, tab.b.writable ? tab.b.location : "") }
                    Timer { id: spring; interval: Tokens.finderSpringDelayMs; onTriggered: tb.window.currentTab = tab.index }
                }
                width: track.width / tb.window.tabs.length; height: track.height
                Rectangle {
                    visible: tab.active || tabDrop.containsDrag
                    anchors.fill: parent; anchors.margins: 1
                    radius: height / 2
                    color: tabDrop.containsDrag ? Tokens.finderDropTarget : Tokens.finderTabActive
                }
                Text {
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 40)
                    text: tab.b ? tab.b.title : ""
                    font: Tokens.subheadlineStyleFont
                    color: tab.active ? Tokens.labelPrimary : Tokens.labelSecondary
                    elide: Text.ElideMiddle
                }
                SFSymbol {
                    visible: hover.hovered
                    x: 10; anchors.verticalCenter: parent.verticalCenter
                    name: "xmark"; pointSize: 9; color: Tokens.labelSecondary
                    TapHandler { onTapped: tb.window.closeTab(tab.index) }
                }
                HoverHandler { id: hover }
                TapHandler { onTapped: tb.window.currentTab = tab.index }
            }
        }
    }
    ToolCapsule {
        x: track.x + track.width + Tokens.finderTabBarInset / 2
        width: Tokens.finderTabPlus; height: Tokens.finderTabPlus
        SFSymbol { anchors.centerIn: parent; name: "plus"; pointSize: 12; color: Tokens.finderGlyph }
        TapHandler { onTapped: tb.window.newTab(tb.window.browser.location, tb.window.browser.view, "") }
    }
}
