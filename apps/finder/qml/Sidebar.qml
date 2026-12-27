import QtQuick
import ShelfKit
import ShelfFinder

// Golden Gate Finder sidebar: edge to edge under the traffic lights; Recents, then Favorites, Locations and Tags
// sections (ref 27-Golden-Gate-Finder-Home-Folder.png: rows on a 32 pt pitch, 28 pt grey selection inset 10 pt,
// accent-tinted symbols, 11 pt semibold grey headers).
Rectangle {
    id: sidebar
    required property var window
    // Open/Save panel sidebar (portal/qml/FilePanel.qml): no traffic lights (rows start at the top), and no
    // Applications (a virtual folder of launchers, nothing to open or save into) or Trash
    property bool panel: false
    color: panel ? Tokens.filePanelSidebar : Tokens.finderSidebar
    topLeftRadius: panel ? Tokens.filePanelRadius : Tokens.windowRadius
    bottomLeftRadius: topLeftRadius
    readonly property var browser: window.browser
    readonly property string current: browser ? browser.location : ""

    readonly property var rows: {
        const home = "file://" + Places.home
        const r = [
            { kind: "item", title: "Recents", url: "recentlyused:/files", symbol: "clock" },
            { kind: "header", title: "Favorites" },
            { kind: "item", title: "Applications", url: "applications:/", symbol: "applications", finderOnly: true },
            { kind: "item", title: "Desktop", url: "file://" + Places.folder("desktop"), symbol: "menubar.dock.rectangle" },
            { kind: "item", title: "Documents", url: "file://" + Places.folder("documents"), symbol: "doc" },
            { kind: "item", title: "Downloads", url: "file://" + Places.folder("downloads"), symbol: "arrow.down.circle" },
            { kind: "item", title: Places.userName, url: home, symbol: "house" },
            { kind: "header", title: "Locations" }
        ]
        if (!panel && FinderConfig.smartFolders.length)
            r.splice(r.length - 1, 0, { kind: "header", title: "Smart Folders" },
                     ...FinderConfig.smartFolders.map(f => ({ kind: "item", title: f.name, url: f.url, symbol: "gearshape", smart: true })))
        for (const v of Places.volumes)
            r.push({ kind: "item", title: v.title, url: v.url, symbol: v.symbol, udi: v.udi, ejectable: v.ejectable, mounted: v.mounted })
        if (Places.networkUrl !== "")   // kio-extras' network:/ isn't always installed; remote:/ is the fallback
            r.push({ kind: "item", title: "Network", url: Places.networkUrl, symbol: "network" })
        if (!panel) r.push({ kind: "item", title: "Trash", url: "trash:/", symbol: "trash" })
        r.push({ kind: "header", title: "Tags" })
        const tags = [["Red", Tokens.finderTagRed], ["Orange", Tokens.finderTagOrange], ["Yellow", Tokens.finderTagYellow],
                      ["Green", Tokens.finderTagGreen], ["Blue", Tokens.finderTagBlue], ["Purple", Tokens.finderTagPurple],
                      ["Gray", Tokens.finderTagGray]]
        for (const t of tags)
            r.push({ kind: "tag", title: t[0], color: t[1] })
        let section = ""
        for (const x of r) {
            if (x.kind === "header") section = x.title
            else x.section = section
        }
        return panel ? r.filter(x => !x.finderOnly) : r
    }

    property string mounting: ""
    Connections {
        target: Places
        function onMounted(udi, url) {
            if (udi !== sidebar.mounting) return
            sidebar.mounting = ""
            sidebar.browser.go(url)
        }
        function onMountFailed(message) {
            if (sidebar.mounting === "") return
            sidebar.mounting = ""
            sidebar.window.app.alert(message)
        }
    }

    WindowDragArea {
        window: sidebar.window
        width: parent.width; height: Tokens.finderSidebarFirstRow
    }
    TrafficLights {
        visible: !sidebar.panel
        x: Tokens.finderTrafficCenter - Tokens.trafficLightFirstCenterX
        y: Tokens.finderTrafficCenter - Tokens.trafficLightDiameter / 2
        active: sidebar.window.active
        onCloseClicked: sidebar.window.close()
        onMinimizeClicked: sidebar.window.showMinimized()
        // green light: full screen in its own Space; Option-click zooms (macOS)
        onZoomClicked: (option) => option ? (sidebar.window.visibility === Window.Maximized ? sidebar.window.showNormal() : sidebar.window.showMaximized())
                                          : (sidebar.window.visibility === Window.FullScreen ? sidebar.window.showNormal() : sidebar.window.showFullScreen())
    }

    ListView {
        id: list
        y: sidebar.panel ? Tokens.filePanelSidebarTop : Tokens.finderSidebarFirstRow
        width: parent.width
        height: parent.height - y
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sidebar.rows
        delegate: Item {
            id: row
            required property var modelData
            readonly property bool header: modelData.kind === "header"
            readonly property bool selected: modelData.kind === "item" ? modelData.url === sidebar.current
                                           : modelData.kind === "tag" && "tags:/" + modelData.title === sidebar.current
            // a click on the chevron, which shows under the pointer, closes a section; Finder remembers it
            readonly property bool closed: FinderConfig.closedSections.includes(header ? modelData.title : modelData.section)
            width: list.width
            height: header ? Tokens.finderSidebarHeaderHeight : closed ? 0 : Tokens.finderSidebarRowPitch
            visible: height > 0
            clip: height < Tokens.finderSidebarRowPitch
            opacity: header || !closed ? 1 : 0
            Behavior on height { MotionAnimation { role: "control"; curve: "easeInOut" } }
            Behavior on opacity { MotionAnimation { role: "control"; curve: "easeInOut" } }
            function press() {
                if (header) { FinderConfig.setSectionClosed(modelData.title, !closed); return }
                if (modelData.mounted === false) {   // a plugged-in drive: mount it, then open it
                    sidebar.mounting = modelData.udi
                    Places.mount(modelData.udi)
                    return
                }
                // tags list through Baloo's tags:/ worker, like Finder's tag smart folders
                sidebar.browser.go(modelData.kind === "tag" ? "tags:/" + modelData.title : modelData.url)
            }
            Accessible.role: Accessible.Button
            Accessible.name: modelData.title || ""
            Accessible.selected: selected
            Accessible.checkable: header
            Accessible.checked: header && !closed
            Accessible.onPressAction: press()

            Text {
                visible: row.header
                x: Tokens.finderSidebarHeaderX
                y: Tokens.finderSidebarHeaderTextY - height / 2
                text: row.modelData.title || ""
                font: Tokens.sidebarHeaderFont
                color: Tokens.finderSidebarHeader
                Accessible.ignored: true
            }
            HoverHandler { id: over; enabled: row.header }
            Item {
                visible: row.header && (over.hovered || row.closed)
                anchors.right: parent.right
                width: 2 * Tokens.finderSidebarRowInset + chevron.width; height: parent.height
                SFSymbol {
                    id: chevron
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Tokens.finderSidebarHeaderTextY - height / 2
                    name: "chevron.right"; pointSize: 9
                    color: Tokens.finderSidebarHeader
                    rotation: row.closed ? 0 : 90
                    Behavior on rotation { MotionAnimation { role: "control"; curve: "easeInOut" } }
                }
                TapHandler { enabled: row.header; onTapped: row.press() }
            }
            Rectangle {
                id: hl
                visible: !row.header && (row.selected || dropArea.containsDrag)
                x: Tokens.finderSidebarRowInset
                y: (parent.height - height) / 2
                width: parent.width - 2 * Tokens.finderSidebarRowInset
                height: Tokens.finderSidebarRowHeight
                radius: Tokens.finderSidebarRowRadius
                color: dropArea.containsDrag ? Tokens.finderDropTarget : sidebar.panel ? Tokens.filePanelSidebarSelection : Tokens.finderSidebarSelection
            }
            SFSymbol {
                visible: row.modelData.kind === "item"
                x: Tokens.finderSidebarIconX - width / 2
                anchors.verticalCenter: parent.verticalCenter
                name: row.modelData.symbol || ""
                pointSize: Tokens.finderSidebarIconSize
                color: sidebar.window.active ? Tokens.accent : Tokens.labelSecondary
            }
            Rectangle {
                visible: row.modelData.kind === "tag"
                x: Tokens.finderSidebarIconX - width / 2
                anchors.verticalCenter: parent.verticalCenter
                width: Tokens.finderTagDot; height: width; radius: width / 2
                color: row.modelData.color || "transparent"
            }
            Text {
                visible: !row.header
                x: Tokens.finderSidebarLabelX
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - Tokens.finderSidebarRowInset - (eject.visible ? eject.width + 4 : 0)
                text: row.modelData.title || ""
                font: row.selected ? Tokens.emphasizedFont : Tokens.bodyFont
                color: Tokens.labelPrimary
                elide: Text.ElideRight
                Accessible.ignored: true
            }
            SFSymbol {
                id: eject
                visible: !!row.modelData.ejectable
                anchors.right: parent.right; anchors.rightMargin: Tokens.finderSidebarRowInset + 6
                anchors.verticalCenter: parent.verticalCenter
                name: "eject"; pointSize: 10
                color: Tokens.labelSecondary
                TapHandler { onTapped: Places.eject(row.modelData.udi) }
            }
            TapHandler {   // a smart folder's own menu
                enabled: !!row.modelData.smart
                acceptedButtons: Qt.RightButton
                onTapped: (p) => {
                    const at = row.mapToItem(sidebar.browser, p.position.x, p.position.y)
                    sidebar.browser.smartUrl = row.modelData.url
                    sidebar.browser.showMenu(at.x, at.y, "smart")
                }
            }
            TapHandler {
                enabled: row.modelData.kind === "item" || row.modelData.kind === "tag"
                onTapped: row.press()
            }
            DropArea {
                id: dropArea
                anchors.fill: parent
                enabled: row.modelData.kind === "item" && (String(row.modelData.url).startsWith("file:") || row.modelData.url === "trash:/")
                keys: ["text/uri-list"]
                onContainsDragChanged: sidebar.browser.springOver(dropArea, row.modelData.url === "trash:/" ? "" : row.modelData.url)
                onDropped: (drop) => sidebar.browser.dropOnto(drop, row.modelData.url)
            }
        }
    }
}
