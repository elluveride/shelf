import QtQuick
import ShelfKit
import ShelfJarvis

// Sidebar: traffic lights and a search field over the conversation list (Pinned first, then Recents, newest
// first). Search runs in the daemon (titles + transcript text) and shows the matching line under each title.
// Hover a row for pin / delete.
Rectangle {
    id: sidebar
    required property var window
    color: Tokens.settingsSidebar
    topLeftRadius: Tokens.windowRadius
    bottomLeftRadius: Tokens.windowRadius

    function focusSearch() { field.forceActiveFocus(); field.selectAll() }
    // Pinned, then Recents, as one flat list with header rows (the daemon already sorts pinned first)
    property var closed: []   // sections that are folded away
    readonly property var rows: {
        const all = Agent.conversations
        const pinned = all.filter((c) => c.pinned), rest = all.filter((c) => !c.pinned)
        let out = []
        for (const [title, list] of [[qsTr("Pinned"), pinned], [qsTr("Recents"), rest]])
            if (list.length) out = out.concat([{ header: title }], closed.indexOf(title) < 0 ? list : [])
        return out
    }

    ListView {
        id: list
        Scroller { of: list }
        objectName: "conversationList"
        anchors.fill: parent
        topMargin: Tokens.jarvisAppListTop
        bottomMargin: Tokens.jarvisAppRowInset
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sidebar.rows
        delegate: Item {
            id: row
            required property var modelData
            required property int index
            readonly property bool isHeader: modelData.header !== undefined
            readonly property bool selected: !isHeader && modelData.id === Agent.currentId
            objectName: isHeader ? "section-" + modelData.header : "conversation-" + modelData.id
            width: list.width
            height: isHeader ? Tokens.jarvisAppSectionHeight : Tokens.jarvisAppRowHeight
            HoverHandler { id: hover; enabled: !row.isHeader }
            Text {
                visible: row.isHeader
                x: Tokens.jarvisAppRowInset + Tokens.jarvisAppRowPadX
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Tokens.jarvisAppNoticeGap
                text: row.modelData.header || ""
                font: Tokens.subheadlineStyleEmphasizedFont
                color: Tokens.labelSecondary
            }
            Loader {
                active: row.isHeader
                anchors.fill: parent
                sourceComponent: SectionChevron {
                    title: row.modelData.header
                    open: sidebar.closed.indexOf(title) < 0
                    rightInset: Tokens.jarvisAppRowInset + Tokens.jarvisAppRowPadX
                    centerY: height - Tokens.jarvisAppNoticeGap - Tokens.sidebarHeaderFont.pixelSize / 2
                    onToggled: sidebar.closed = open ? sidebar.closed.concat([title]) : sidebar.closed.filter((s) => s !== title)
                }
            }
            Rectangle {
                x: Tokens.jarvisAppRowInset
                width: parent.width - 2 * Tokens.jarvisAppRowInset
                height: parent.height
                radius: Tokens.jarvisAppRowRadius
                visible: row.selected
                color: sidebar.window.active ? Qt.tint(Tokens.accent, Tokens.settingsSidebarSelectionShade) : Tokens.settingsSidebarSelectionInactive
            }
            Column {
                visible: !row.isHeader
                x: Tokens.jarvisAppRowInset + Tokens.jarvisAppRowPadX
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - Tokens.jarvisAppRowInset - Tokens.jarvisAppRowPadX - (hover.hovered ? actions.width : 0)
                Row {
                    width: parent.width
                    spacing: Tokens.jarvisAppNoticeGap
                    SFSymbol {
                        visible: row.modelData.busy === true
                        anchors.verticalCenter: parent.verticalCenter
                        name: "ellipsis"; pointSize: Tokens.jarvisAppPinGlyph
                        color: row.selected && sidebar.window.active ? Tokens.settingsLabelOnAccent : Tokens.accent
                    }
                    Text {
                        width: parent.width
                        text: row.modelData.title || qsTr("New Conversation")
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight
                        font: Tokens.emphasizedFont
                        color: row.selected && sidebar.window.active ? Tokens.settingsLabelOnAccent : Tokens.labelPrimary
                    }
                }
                Text {
                    width: parent.width
                    text: row.modelData.snippet || ""
                    horizontalAlignment: Text.AlignLeft
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    font: Tokens.subheadlineStyleFont
                    color: row.selected && sidebar.window.active ? Tokens.settingsLabelOnAccent : Tokens.labelSecondary
                }
            }
            TapHandler { enabled: !row.isHeader; onTapped: Agent.open(row.modelData.id) }
            Row {
                id: actions
                visible: hover.hovered && !row.isHeader
                anchors { right: parent.right; rightMargin: Tokens.jarvisAppRowInset + Tokens.jarvisAppRowPadX / 2; verticalCenter: parent.verticalCenter }
                spacing: 0
                Repeater {
                    model: [{ id: "pin", symbol: "pin.fill" }, { id: "delete", symbol: "trash" }]
                    Item {
                        required property var modelData
                        objectName: "row-" + modelData.id
                        width: Tokens.jarvisAppHeaderButton * 0.8; height: width
                        SFSymbol {
                            anchors.centerIn: parent
                            name: parent.modelData.symbol
                            pointSize: Tokens.jarvisAppPinGlyph + 2
                            color: parent.modelData.id === "pin" && row.modelData.pinned ? Tokens.jarvisAppPin
                                   : row.selected && sidebar.window.active ? Tokens.settingsLabelOnAccent : Tokens.labelSecondary
                        }
                        TapHandler {
                            onTapped: parent.modelData.id === "pin" ? Agent.setPinnedFor(row.modelData.id, !row.modelData.pinned)
                                                                    : Agent.remove(row.modelData.id)
                        }
                    }
                }
            }
        }
        Text {   // empty list
            visible: list.count === 0
            x: Tokens.jarvisAppRowInset + Tokens.jarvisAppRowPadX
            y: Tokens.jarvisAppListTop + Tokens.jarvisAppRowPadX
            width: list.width - 2 * x
            wrapMode: Text.WordWrap
            text: Agent.query ? qsTr("No conversations match “%1”.").arg(Agent.query)
                  : qsTr("Your conversations with Jarvis appear here, from Spotlight, the menu bar and this window.")
            font: Tokens.subheadlineStyleFont
            color: Tokens.labelSecondary
        }
    }

    // band behind the traffic lights and the search field; the list slides under it
    Rectangle {
        width: parent.width; height: Tokens.jarvisAppListTop
        topLeftRadius: Tokens.windowRadius
        color: Tokens.settingsSearchBand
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
    }

    Rectangle {
        id: search
        x: Tokens.settingsSearchInset; y: Tokens.settingsSearchTop
        width: parent.width - 2 * x; height: Tokens.settingsSearchHeight
        radius: height / 2
        color: Tokens.settingsSearchField
        border.width: 1
        border.color: Tokens.settingsSearchStroke
        SFSymbol {
            id: glass
            x: Tokens.settingsSearchGlyphX; anchors.verticalCenter: parent.verticalCenter
            name: "magnifyingglass"; pointSize: Tokens.settingsSearchGlyph; color: Tokens.labelSecondary
        }
        TextInput {
            id: field
            objectName: "searchField"
            x: glass.x + glass.width + Tokens.settingsSearchTextGap
            width: parent.width - x - Tokens.settingsSearchGlyphX
            anchors.verticalCenter: parent.verticalCenter
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight
            selectedTextColor: color
            clip: true
            onTextChanged: searchDelay.restart()
            Keys.onEscapePressed: text = ""
            Timer { id: searchDelay; interval: Tokens.motionDuration("control"); onTriggered: Agent.query = field.text }
            Text {
                visible: field.text === ""
                text: qsTr("Search")
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
        }
    }
}
