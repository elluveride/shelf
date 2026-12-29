import QtQuick
import ShelfKit
import ShelfFinder

// Unified toolbar (ref 27-Golden-Gate-Finder-Home-Folder.png, toolbar band 52 pt, every control centred at 26 pt):
// back/forward capsule, bold title, view switcher capsule (Icons/List/Columns/Gallery), Group (sort) button,
// Share/Tags/Actions capsule, and the round search button that turns into a search field (-Finder-Search.png).
Rectangle {
    id: bar
    required property var window
    readonly property var browser: window.browser
    color: Tokens.finderContent
    topRightRadius: Tokens.windowRadius
    // without the sidebar the traffic lights stand here
    readonly property real lead: window.sideWidth > 0 ? 0 : Tokens.finderTrafficCenter + 2 * Tokens.trafficLightSpacing + Tokens.trafficLightDiameter / 2
    topLeftRadius: lead > 0 ? Tokens.windowRadius : 0
    height: Tokens.finderToolbarHeight
    property bool searchOpen: false

    function startSearch() {
        searchOpen = true
        field.forceActiveFocus()
        field.selectAll()
    }
    // toolbar menus open just under their button (the menu lives in the Browser, which starts below the toolbar)
    function menuUnder(item, kind) {
        const p = item.mapToItem(bar.browser, 0, item.height + 4)
        bar.browser.showMenu(p.x, p.y, kind)
    }
    function endSearch() {
        searchOpen = false
        field.text = ""
        if (browser) { browser.search = ""; browser.focusView() }
    }

    WindowDragArea {
        window: bar.window
        anchors.fill: parent
    }

    // ---- back / forward
    ToolCapsule {
        id: nav
        x: Tokens.finderNavX - Tokens.finderSidebarWidth + bar.lead
        y: (bar.height - height) / 2
        width: Tokens.finderNavWidth
        Rectangle { anchors.centerIn: parent; width: 1; height: parent.height - 18; color: Tokens.separator }
        Row {
            anchors.fill: parent
            ToolButton { width: nav.width / 2; symbol: "chevron.left"; enabled: !!bar.browser && bar.browser.canGoBack; onClicked: bar.browser.back() }
            ToolButton { width: nav.width / 2; symbol: "chevron.right"; enabled: !!bar.browser && bar.browser.canGoForward; onClicked: bar.browser.forward() }
        }
    }
    Text {
        x: Tokens.finderTitleX - Tokens.finderSidebarWidth + bar.lead
        anchors.verticalCenter: nav.verticalCenter
        width: Math.max(0, right.x - x - Tokens.finderToolbarGap)   // viewGroup.x is Row-relative (was always 0: no title)
        horizontalAlignment: Text.AlignLeft
        text: bar.browser ? bar.browser.title : ""
        font: Tokens.finderTitleFont
        color: bar.window.active ? Tokens.finderTitle : Tokens.labelTertiary
        elide: Text.ElideRight
    }

    // ---- right-aligned groups
    Row {
        id: right
        anchors.right: parent.right
        anchors.rightMargin: Tokens.finderToolbarRight
        y: (parent.height - Tokens.finderControlHeight) / 2
        spacing: Tokens.finderToolbarGap
        ToolCapsule {
            id: viewGroup
            width: Tokens.finderViewGroupWidth
            readonly property var views: [["icons", "square.grid.2x2"], ["list", "list.bullet"], ["columns", "rectangle.split.3x1"],
                                         ["gallery", "rectangle.bottomthird.inset.filled"]]
            readonly property real pad: (width - 4 * Tokens.finderViewButtonPitch) / 2
            Repeater {
                model: viewGroup.views
                Item {
                    required property var modelData
                    required property int index
                    readonly property bool on: !!bar.browser && bar.browser.view === modelData[0]
                    x: viewGroup.pad + index * Tokens.finderViewButtonPitch
                    width: Tokens.finderViewButtonPitch; height: viewGroup.height
                    Rectangle {
                        visible: parent.on
                        anchors.centerIn: parent
                        width: Tokens.finderViewPillWidth; height: Tokens.finderViewPillHeight
                        radius: height / 2
                        color: Tokens.finderViewPill
                    }
                    Rectangle {   // dividers between unselected neighbours
                        visible: index > 0 && !parent.on && !(bar.browser && bar.browser.view === viewGroup.views[index - 1][0])
                        x: 0; anchors.verticalCenter: parent.verticalCenter
                        width: 1; height: parent.height - 18
                        color: Tokens.separator
                    }
                    SFSymbol {
                        anchors.centerIn: parent
                        name: parent.modelData[1]
                        pointSize: Tokens.finderToolbarSymbol
                        color: Tokens.finderGlyph
                    }
                    TapHandler { onTapped: bar.browser.setView(parent.modelData[0]) }
                }
            }
        }
        ToolCapsule {
            id: group
            width: Tokens.finderGroupButtonWidth
            Row {
                anchors.centerIn: parent
                spacing: 2
                SFSymbol { name: "square.grid.3x2"; pointSize: Tokens.finderToolbarSymbol - 1; color: Tokens.finderGlyph; anchors.verticalCenter: parent.verticalCenter }
                SFSymbol { name: "chevron.down"; pointSize: 8; color: Tokens.finderGlyph; anchors.verticalCenter: parent.verticalCenter }
            }
            TapHandler { onTapped: bar.menuUnder(group, "sort") }
        }
        ToolCapsule {
            id: actions
            visible: !bar.searchOpen
            width: Tokens.finderActionsWidth
            readonly property real pad: (width - 3 * Tokens.finderActionButtonPitch) / 2
            Row {
                x: actions.pad
                height: parent.height
                ToolButton {
                    id: share
                    width: Tokens.finderActionButtonPitch; symbol: "square.and.arrow.up"
                    enabled: !!bar.browser && bar.browser.selectionCount > 0
                    onClicked: bar.menuUnder(share, "share")
                }
                ToolButton {
                    id: tagButton
                    width: Tokens.finderActionButtonPitch; symbol: "tag"
                    enabled: !!bar.browser && bar.browser.selectionCount > 0
                    onClicked: bar.menuUnder(tagButton, "tags")
                }
                ToolButton {
                    id: more
                    width: Tokens.finderActionButtonPitch; symbol: "ellipsis"
                    onClicked: bar.menuUnder(more, "actions")
                }
            }
        }
        // search: a round button, or the field while searching
        ToolCapsule {
            id: search
            width: bar.searchOpen ? Tokens.finderSearchFieldWidth : Tokens.finderSearchSize
            border.color: field.activeFocus ? Tokens.accent : Tokens.finderCapsuleStroke
            border.width: field.activeFocus ? 2 : 1
            Behavior on width { MotionAnimation { role: "popover"; curve: "easeOut" } }
            SFSymbol {
                x: bar.searchOpen ? 12 : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                name: "magnifyingglass"
                pointSize: bar.searchOpen ? 12 : Tokens.finderToolbarSymbol
                color: bar.searchOpen ? Tokens.labelSecondary : Tokens.finderGlyph
            }
            TapHandler { enabled: !bar.searchOpen; onTapped: bar.startSearch() }
            TextInput {
                id: field
                visible: bar.searchOpen
                x: 34; width: parent.width - x - 30
                anchors.verticalCenter: parent.verticalCenter
                font: Tokens.bodyFont
                color: Tokens.labelPrimary
                selectionColor: Tokens.textHighlight; selectedTextColor: color
                clip: true
                onTextChanged: searchDelay.restart()
                Keys.onEscapePressed: bar.endSearch()
                Keys.onDownPressed: bar.browser.focusView()
            }
            SFSymbol {
                visible: bar.searchOpen && field.text !== ""
                anchors.right: parent.right; anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                name: "xmark.circle.fill"; pointSize: 11
                color: Tokens.labelTertiary
                TapHandler { onTapped: bar.endSearch() }
            }
            Timer {
                id: searchDelay
                interval: 300
                onTriggered: if (bar.browser) bar.browser.search = field.text.trim()
            }
        }
    }
    Connections {
        target: bar.window
        function onCurrentTabChanged() { bar.searchOpen = false; field.text = "" }
    }
}
