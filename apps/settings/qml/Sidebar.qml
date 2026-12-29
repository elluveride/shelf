import QtQuick
import ShelfKit
import ShelfSettings
import "Panes.js" as Panes
import "SearchIndex.js" as SearchIndex

// Golden Gate sidebar: edge to edge under the traffic lights, search field, account row, pane list in blocks.
// The account row scrolls with the list, and the list slides under the (translucent) search band like macOS.
// Keys: Up/Down walk the panes (and open them, as macOS does), Cmd+F focuses the search field, Down/Return in the
// field moves into the results, Escape clears it.
Item {
    id: sidebar
    required property var window
    // a little of the desktop comes through at the edges, blurred by KWin (main.cpp asks for it); not in the background and not
    // with Reduce transparency or Increase contrast
    property bool glass: false
    readonly property real drop: Screen.devicePixelRatio >= 2 ? Tokens.labelDrop : 0
    readonly property color secondary: Tokens.increaseContrast ? Tokens.labelSecondary : Tokens.settingsSidebarSecondary
    ShaderEffect {
        anchors.fill: parent
        readonly property size itemSize: Qt.size(width, height)
        readonly property real radius: Tokens.windowRadius
        readonly property real through: sidebar.glass ? Tokens.settingsSidebarThrough[Tokens.dark ? 1 : 0] : 0
        readonly property real fade: Tokens.settingsSidebarThroughFade
        readonly property color color: Tokens.settingsSidebar
        fragmentShader: "qrc:/shelfkit/shaders/sidebarglass.frag.qsb"
    }
    readonly property string selectedId: window.query !== "" && indexOf(chosen) >= 0 ? chosen
                                         : window.current ? (window.current.parent || window.current.id) : ""
    function open(id) { chosen = id; window.openPane(id) }
    readonly property var rows: Panes.filter(window.query, SystemInfo.hasBattery, InputDevices.hasTouchpad, SearchIndex.rows,
                                              ShellSettings.onlyPresent ? SystemInfo.absent : [])
    property string chosen: ""   // the search result opened last (several can lead to one pane)
    readonly property real bandHeight: Tokens.settingsSearchTop + Tokens.settingsSearchHeight

    function focusSearch() {
        field.forceActiveFocus()
        field.selectAll()
    }
    function indexOf(id) {
        for (let i = 0; i < rows.length; ++i)
            if (rows[i].id === id)
                return i
        return -1
    }
    // Return opens the setting itself when the query names it better than its pane
    function bestIsInside() {
        const q = window.query.trim().toLowerCase()
        return Panes.score(rows[1].title, q) > Panes.score(rows[0].title, q)
    }
    function step(delta) {
        if (!rows.length)
            return
        const i = indexOf(selectedId)
        const n = i < 0 ? (delta > 0 ? 0 : rows.length - 1) : Math.max(0, Math.min(rows.length - 1, i + delta))
        open(rows[n].id)
        reveal()
    }
    // the selected row, clear of the search band and the bottom margin (a pane opened by a link can be far down)
    function reveal() {
        const i = indexOf(selectedId)
        if (i < 0)
            return
        if (!list.itemAtIndex(i))
            list.forceLayout()          // at the start: the rows near the top don't need a jump, which left the list 5 pt off
        if (!list.itemAtIndex(i))
            list.positionViewAtIndex(i, ListView.Center)
        const it = list.itemAtIndex(i)
        if (!it || list.height <= 0)
            return
        const below = it.y + it.height + list.bottomMargin - list.height
        if (list.contentY < below) list.contentY = below
        else if (list.contentY > it.y - bandHeight) list.contentY = it.y - bandHeight
    }
    onSelectedIdChanged: Qt.callLater(reveal)

    ListView {
        id: list
        Scroller { of: list }
        anchors.fill: parent
        topMargin: sidebar.bandHeight
        bottomMargin: Tokens.settingsRowInset
        clip: true
        focus: true
        activeFocusOnTab: true
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        model: sidebar.rows
        Component.onCompleted: Qt.callLater(sidebar.reveal)
        Keys.onUpPressed: sidebar.step(-1)
        Keys.onDownPressed: sidebar.step(1)
        header: Item {   // the local user (Shelf has no cloud account); scrolls away with the list
            width: list.width
            // search results start right under the field; the account row only shows in the full list
            visible: sidebar.window.query === ""
            height: visible ? Tokens.settingsListTop - sidebar.bandHeight : Tokens.settingsRowInset
            Rectangle {
                id: avatar
                x: Tokens.settingsAvatarX
                y: Tokens.settingsAccountTop - sidebar.bandHeight + (Tokens.settingsAccountHeight - height) / 2
                width: Tokens.settingsAvatar; height: width; radius: width / 2
                clip: true
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.lighter(Tokens.settingsIconGrey, 1.15) }
                    GradientStop { position: 1; color: Tokens.settingsIconGrey }
                }
                Text {
                    visible: face.status !== Image.Ready
                    anchors.centerIn: parent
                    text: SystemInfo.userName.split(" ").map(w => w.charAt(0)).join("").slice(0, 2).toUpperCase()
                    font: Tokens.title3StyleEmphasizedFont
                    color: Tokens.settingsLabelOnAccent
                }
                Image {
                    id: face
                    anchors.fill: parent
                    source: SystemInfo.avatar
                    sourceSize: Qt.size(width * 2, height * 2)
                    fillMode: Image.PreserveAspectCrop
                    visible: status === Image.Ready
                }
            }
            Column {
                x: avatar.x + avatar.width + Tokens.settingsAccountTextGap
                anchors.verticalCenter: avatar.verticalCenter
                width: parent.width - x - Tokens.settingsRowInset
                Text { width: parent.width; text: SystemInfo.userName; font: Tokens.emphasizedFont; color: Tokens.labelPrimary; elide: Text.ElideRight }
                Text { width: parent.width; text: qsTr("Local Account"); font: Tokens.subheadlineStyleFont; color: sidebar.secondary }
            }
        }
        delegate: Item {
            id: rowItem
            required property var modelData
            readonly property bool selected: modelData.id === sidebar.selectedId
            width: list.width
            height: Tokens.settingsRowHeight + (modelData.gap ? Tokens.settingsSectionGap : 0)
            Rectangle {
                visible: rowItem.selected
                x: Tokens.settingsRowInset
                y: parent.height - height
                width: parent.width - 2 * Tokens.settingsRowInset
                height: Tokens.settingsRowHeight
                radius: Tokens.settingsRowRadius
                // macOS greys the selection out while the sidebar doesn't have focus (search field typing)
                color: sidebar.window.active ? Qt.tint(Tokens.accent, Tokens.settingsSidebarSelectionShade) : Tokens.settingsSidebarSelectionInactive
            }
            PaneIcon {
                visible: !rowItem.modelData.sub
                x: Tokens.settingsIconX
                y: parent.height - Tokens.settingsRowHeight + (Tokens.settingsRowHeight - height) / 2
                symbol: rowItem.modelData.icon
                tint: rowItem.modelData.tint
            }
            Text {
                x: Tokens.settingsLabelX
                y: parent.height - Tokens.settingsRowHeight + (Tokens.settingsRowHeight - height) / 2
                width: parent.width - x - Tokens.settingsRowInset
                objectName: "sidebarRow-" + rowItem.modelData.id
                text: rowItem.modelData.title
                font: rowItem.selected ? Tokens.emphasizedFont : Tokens.bodyFont
                color: rowItem.selected && sidebar.window.active ? Tokens.settingsLabelOnAccent : Tokens.settingsSidebarLabel
                elide: Text.ElideRight
            }
            TapHandler {
                onTapped: {
                    list.forceActiveFocus()
                    sidebar.open(rowItem.modelData.id)
                }
            }
        }
    }

    Text {
        visible: sidebar.rows.length === 0
        y: sidebar.bandHeight + Tokens.settingsRowHeight
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("No Results")
        font: Tokens.bodyFont
        color: sidebar.secondary
    }

    // Translucent band behind the traffic lights and the search field; the list slides under it.
    Rectangle {
        width: parent.width; height: sidebar.bandHeight + Tokens.settingsSearchBandFade
        topLeftRadius: Tokens.windowRadius
        opacity: sidebar.glass ? Math.max(0, Math.min(1, (list.contentY - list.originY + list.topMargin) / Tokens.settingsSearchBandFade)) : 1   // nothing under it yet
        gradient: Gradient {
            GradientStop { position: 0; color: Tokens.settingsSearchBand }
            GradientStop { position: sidebar.bandHeight / (sidebar.bandHeight + Tokens.settingsSearchBandFade); color: Tokens.settingsSearchBand }
            GradientStop { position: 1; color: Qt.rgba(Tokens.settingsSearchBand.r, Tokens.settingsSearchBand.g, Tokens.settingsSearchBand.b, 0) }
        }
    }
    WindowDragArea {
        window: sidebar.window
        zoomOnDoubleClick: false
        width: parent.width; height: Tokens.settingsSearchTop
    }
    TrafficLights {
        x: Tokens.settingsTrafficCenter - Tokens.trafficLightFirstCenterX
        y: Tokens.settingsTrafficCenter - Tokens.trafficLightDiameter / 2
        active: sidebar.window.active
        onCloseClicked: sidebar.window.close()
        onMinimizeClicked: sidebar.window.showMinimized()
        onZoomClicked: sidebar.window.zoom()
    }

    Rectangle {
        id: search
        x: Tokens.settingsSearchInset; y: Tokens.settingsSearchTop
        width: parent.width - 2 * x; height: Tokens.settingsSearchHeight
        radius: height / 2
        color: Tokens.settingsSearchField
        CapsuleStroke { id: stroke; soft: Tokens.settingsSearchStroke; along: Tokens.capsuleStrokeSearchTop; ends: Tokens.capsuleStrokeSearchSide }
        Rectangle {   // glass rim: bright top and bottom edges inside the stroke
            anchors.fill: parent; anchors.margins: stroke.fine ? 0 : 1
            radius: height / 2
            color: "transparent"
            border.width: stroke.fine ? stroke.hair : 1
            border.color: Tokens.settingsSearchHighlight
        }
        FocusRing { target: field; targetRadius: -1 }
        SFSymbol {
            id: glass
            x: Tokens.settingsSearchGlyphX; anchors.verticalCenter: parent.verticalCenter
            name: "magnifyingglass"; pointSize: Tokens.settingsSearchGlyph; color: sidebar.secondary
        }
        TextInput {
            id: field
            x: glass.x + glass.width + Tokens.settingsSearchTextGap
            width: parent.width - x - Tokens.settingsSearchGlyphX
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: sidebar.drop
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight
            selectedTextColor: color
            clip: true
            activeFocusOnTab: true
            onTextChanged: sidebar.window.query = text
            Keys.onEscapePressed: { text = ""; list.forceActiveFocus() }
            Keys.onDownPressed: list.forceActiveFocus()
            Keys.onReturnPressed: {
                if (sidebar.rows.length)
                    sidebar.open(sidebar.rows[sidebar.rows[0].sub === false && sidebar.rows.length > 1 && sidebar.bestIsInside() ? 1 : 0].id)
                list.forceActiveFocus()
            }
            Text {
                visible: field.text === ""
                text: qsTr("Search")
                font: Tokens.bodyFont
                color: sidebar.secondary
            }
        }
    }
}
