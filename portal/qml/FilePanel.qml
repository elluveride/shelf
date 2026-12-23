import QtQuick
import QtQuick.Window
import ShelfKit
import ShelfFinder

// Shelf's Open/Save panel (ref 27-Golden-Gate-TextEdit-Open.png: 880 x 448 pt, no title bar, Finder's sidebar
// edge to edge on the left, a toolbar band, the file browser, and a bottom bar with Cancel / Open). The browser is
// Finder's own (ShelfFinder Browser in panel mode: same views, models, selection, keyboard and drag and drop).
// Save panels add the "Save As:" header and collapse to the small panel (Where: pop-up) with the disclosure button.
Window {
    id: panel
    required property var request
    property var app
    readonly property var browser: browserItem
    readonly property bool saving: request.mode !== "open"
    property bool expanded: !saving || request.saveExpanded
    readonly property real headerHeight: saving ? header.height : 0

    title: request.title !== "" ? request.title : (saving ? "Save" : "Open")
    flags: Qt.Dialog | Qt.FramelessWindowHint
    color: "transparent"
    minimumWidth: expanded ? Tokens.filePanelMinWidth : Tokens.filePanelCollapsedWidth
    minimumHeight: expanded ? Tokens.filePanelMinHeight : collapsedHeight
    maximumHeight: expanded ? 16384 : collapsedHeight
    readonly property real collapsedHeight: headerHeight + accessory.height + Tokens.filePanelBottomBarHeight
    readonly property real expandedHeight: Tokens.filePanelHeight + (saving ? Tokens.filePanelSaveHeaderHeight : 0) + accessory.height
    width: expanded ? Tokens.filePanelWidth : Tokens.filePanelCollapsedWidth
    height: expanded ? expandedHeight : collapsedHeight
    onExpandedChanged: {
        if (saving) request.saveExpanded = expanded
        width = expanded ? Tokens.filePanelWidth : Tokens.filePanelCollapsedWidth
        height = expanded ? expandedHeight : collapsedHeight
    }

    // ---- what Cancel / the default button do
    function entryOf(u) { return browserItem.entryFor(u) }
    readonly property var chosen: {
        const sel = browserItem.selectedUrls()
        if (request.mode !== "open") return []
        const out = []
        for (const u of sel) {
            const e = entryOf(u)
            if (!e) continue
            const target = e.targetUrl || e.url
            if (request.directory ? e.isDir : (!e.isDir && request.allows(e.name, e.mime, false))) out.push(target)
        }
        if (request.directory && out.length === 0 && browserItem.scheme === "file") out.push(browserItem.location)
        return out.filter(u => request.isLocal(u))
    }
    readonly property string saveName: saving && request.mode === "save" ? request.finalName(header.field.text) : ""
    readonly property bool nameValid: saveName !== "" && saveName.indexOf("/") < 0 && saveName !== "." && saveName !== ".."
    readonly property bool canAccept: browserItem.scheme === "file" && (request.mode === "open" ? chosen.length > 0
                                    : request.mode === "save" ? nameValid : true)
    readonly property string defaultLabel: {
        if (request.mode === "open" && !request.directory) {
            const sel = browserItem.selectedUrls()
            const e = sel.length === 1 ? entryOf(sel[0]) : null
            if (e && e.isDir) return "Open"   // a selected folder: the default button opens it
        }
        return request.acceptLabel
    }

    function acceptPanel() {
        if (alert.visible) return
        const b = browserItem
        if (request.mode === "open") {
            const sel = b.selectedUrls()
            const e = sel.length === 1 ? entryOf(sel[0]) : null
            if (!request.directory && e && e.isDir) { b.openEntry(e); return }
            if (chosen.length > 0) request.accept(request.multiple ? chosen : [chosen[0]])
            return
        }
        if (b.scheme !== "file") return
        if (request.mode === "save") {
            if (!nameValid) return
            const url = request.childUrl(b.location, saveName)
            if (request.exists(url)) {
                alert.show("\u201c" + saveName + "\u201d already exists. Do you want to replace it?",
                           "A file or folder with the same name already exists in the folder " + FileOps.displayName(b.location)
                           + ". Replacing it will overwrite its current contents.", "Replace", () => request.accept([url]))
                return
            }
            request.accept([url])
            return
        }
        // savefiles: into the selected folder, else the current one
        const sel = b.selectedUrls()
        const e = sel.length === 1 ? entryOf(sel[0]) : null
        const folder = e && e.isDir ? (e.targetUrl || e.url) : b.location
        const clash = request.existingIn(folder)
        if (clash.length > 0) {
            alert.show(clash.length === 1 ? "\u201c" + clash[0] + "\u201d already exists. Do you want to replace it?"
                                          : clash.length + " items already exist. Do you want to replace them?",
                       "Replacing will overwrite their current contents.", "Replace", () => request.accept([folder]))
            return
        }
        request.accept([folder])
    }
    function chooseEntry(e) {   // double-click / Return on a file the filters accept
        if (request.mode !== "open") return
        const target = e.targetUrl || e.url
        if (request.isLocal(target)) request.accept([target])
    }

    Shortcut { sequences: ["Escape", "Ctrl+."]; enabled: !alert.visible; onActivated: panel.request.cancel() }
    Shortcut { sequences: ["Ctrl+Shift+N"]; enabled: browserItem.writable; onActivated: browserItem.newFolder() }
    Shortcut { sequences: ["Ctrl+F"]; enabled: panel.expanded; onActivated: toolbar.searchField.forceActiveFocus() }
    Shortcut { sequences: ["Meta+Y", "Ctrl+Y"]; enabled: panel.expanded && !header.field.activeFocus; onActivated: browserItem.quickLook() }
    Shortcut { sequences: ["Ctrl+Up"]; onActivated: browserItem.up() }
    Shortcut { sequences: ["Ctrl+["]; onActivated: browserItem.back() }
    Shortcut { sequences: ["Ctrl+]"]; onActivated: browserItem.forward() }
    Shortcut { sequences: ["Ctrl+1"]; onActivated: browserItem.setView("icons") }
    Shortcut { sequences: ["Ctrl+2"]; onActivated: browserItem.setView("list") }
    Shortcut { sequences: ["Ctrl+3"]; onActivated: browserItem.setView("columns") }
    Shortcut { sequences: ["Ctrl+4"]; onActivated: browserItem.setView("gallery") }
    Shortcut { sequences: ["Ctrl+Shift+D"]; onActivated: browserItem.go("file://" + Places.folder("desktop")) }
    Shortcut { sequences: ["Ctrl+Shift+H"]; onActivated: browserItem.go("file://" + Places.home) }
    Shortcut { sequences: ["Ctrl+Shift+O"]; onActivated: browserItem.go("file://" + Places.folder("documents")) }
    Shortcut { sequences: ["Ctrl+Alt+L"]; onActivated: browserItem.go("file://" + Places.folder("downloads")) }

    // Save: the name field has focus with the base name selected (like macOS), once the browser has taken focus for
    // its first folder (Browser.enter() focuses its view)
    function focusName() {
        header.field.forceActiveFocus()
        header.field.select(0, request.baseNameLength(header.field.text))
    }
    Component.onCompleted: if (request.mode === "save") Qt.callLater(focusName)
    onActiveChanged: if (active && request.mode === "save" && !nameFocused) { nameFocused = true; Qt.callLater(focusName) }
    property bool nameFocused: false

    Rectangle {   // the panel body; children draw their own rounded corners where they touch the edge
        id: body
        anchors.fill: parent
        radius: Tokens.filePanelRadius
        color: Tokens.filePanelContent
        border.width: 0

        SaveHeader {
            id: header
            visible: panel.saving
            panel: panel
            width: parent.width
        }

        Sidebar {
            id: sidebar
            visible: panel.expanded
            window: panel
            panel: true
            y: panel.headerHeight
            width: Tokens.filePanelSidebarWidth
            height: parent.height - y
            topLeftRadius: panel.saving ? 0 : Tokens.filePanelRadius
            bottomLeftRadius: Tokens.filePanelRadius
        }

        PanelToolbar {
            id: toolbar
            visible: panel.expanded
            panel: panel
            x: sidebar.width; y: panel.headerHeight
            width: parent.width - x
            topRightRadius: panel.saving ? 0 : Tokens.filePanelRadius
        }

        Item {
            id: content
            visible: panel.expanded
            x: sidebar.width; y: toolbar.y + toolbar.height
            width: parent.width - x
            height: bottomArea.y - y
            clip: true
            Browser {
                id: browserItem
                window: panel
                app: panel.app
                startUrl: panel.request.startFolder
                startView: "icons"
                panel: true
                panelMultiple: panel.request.multiple
                panelAllows: { const i = panel.request.filterIndex; return (n, m, d) => panel.request.allows(n, m, d) }
                onPanelChose: (e) => panel.chooseEntry(e)
                onPanelDefault: panel.acceptPanel()
            }
        }

        Item {
            id: bottomArea
            x: panel.expanded ? sidebar.width : 0
            width: parent.width - x
            y: parent.height - height
            height: accessory.height + Tokens.filePanelBottomBarHeight
            AccessoryBar {
                id: accessory
                request: panel.request
                width: parent.width
                onFilterPicked: (i) => { if (panel.request.mode === "save") header.field.text = panel.request.nameForFilter(header.field.text, i) }
            }
            Rectangle {
                y: accessory.height
                width: parent.width; height: Tokens.filePanelBottomBarHeight
                color: Tokens.filePanelContent
                bottomRightRadius: Tokens.filePanelRadius
                bottomLeftRadius: panel.expanded ? 0 : Tokens.filePanelRadius
                Rectangle { visible: !accessory.visible && panel.expanded; width: parent.width; height: 1; color: Tokens.filePanelSeparator }
                WindowDragArea { window: panel; anchors.fill: parent }
                PanelButton {
                    visible: panel.expanded && (panel.saving || panel.request.directory)
                    x: Tokens.filePanelInset
                    anchors.verticalCenter: parent.verticalCenter
                    text: "New Folder"
                    enabled: browserItem.writable
                    onClicked: browserItem.newFolder()
                }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: Tokens.filePanelInset
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Tokens.filePanelButtonGap
                    PanelButton { text: "Cancel"; onClicked: panel.request.cancel() }
                    PanelButton {
                        text: panel.defaultLabel
                        isDefault: true
                        enabled: panel.canAccept || panel.defaultLabel !== panel.request.acceptLabel
                        onClicked: panel.acceptPanel()
                    }
                }
            }
        }

        PanelAlert { id: alert }
    }
    Rectangle {   // the window rim every Golden Gate window has (shelf-decoration draws it for decorated ones)
        anchors.fill: parent
        radius: Tokens.filePanelRadius
        color: "transparent"
        border.width: Tokens.windowOutlineInnerHighlight
        border.color: Tokens.windowHighlight
        z: 150
    }

    // frameless: resize from the edges (Fitts-style band just inside the rounded body)
    Repeater {
        model: [[Qt.LeftEdge, 0, 0, 0, 1], [Qt.RightEdge, 1, 0, 0, 1], [Qt.TopEdge, 0, 0, 1, 0], [Qt.BottomEdge, 0, 1, 1, 0],
                [Qt.LeftEdge | Qt.BottomEdge, 0, 1, 0, 0], [Qt.RightEdge | Qt.BottomEdge, 1, 1, 0, 0]]
        MouseArea {
            required property var modelData
            readonly property real e: Tokens.filePanelResizeEdge
            enabled: panel.expanded
            x: modelData[1] ? panel.width - e : 0
            y: modelData[2] ? panel.height - e : 0
            width: modelData[3] ? panel.width : e
            height: modelData[4] ? panel.height : e
            z: 200
            cursorShape: modelData[0] === Qt.LeftEdge || modelData[0] === Qt.RightEdge ? Qt.SizeHorCursor
                       : modelData[0] === Qt.TopEdge || modelData[0] === Qt.BottomEdge ? Qt.SizeVerCursor
                       : modelData[0] === (Qt.LeftEdge | Qt.BottomEdge) ? Qt.SizeBDiagCursor : Qt.SizeFDiagCursor
            onPressed: panel.startSystemResize(modelData[0])
        }
    }
}
