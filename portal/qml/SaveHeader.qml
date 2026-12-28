import QtQuick
import ShelfKit
import ShelfFinder

// Save panel header (macOS NSSavePanel; no Golden Gate save panel ref in the pack, so sizes are guessed): "Save As:"
// with the name field, the disclosure button that expands the panel into the full browser, and, collapsed, the
// "Where:" pop-up (Favorites + the current folder). SaveFiles has no name: it lists the files being saved.
Rectangle {
    id: header
    required property var panel
    readonly property var request: panel.request
    property alias field: nameInput
    readonly property bool collapsed: !panel.expanded
    color: Tokens.filePanelContent
    topLeftRadius: Tokens.filePanelRadius
    topRightRadius: Tokens.filePanelRadius
    height: collapsed ? Tokens.filePanelSaveHeaderHeight + Tokens.filePanelControlHeight + Tokens.filePanelGap
                      : Tokens.filePanelSaveHeaderHeight

    WindowDragArea { window: header.panel; anchors.fill: parent }

    readonly property real rowY: (Tokens.filePanelSaveHeaderHeight - Tokens.filePanelFieldHeight) / 2
    readonly property real fieldX: (width - Tokens.filePanelSaveFieldWidth) / 2 + Tokens.filePanelSaveLabelWidth / 2

    Text {
        anchors.right: fieldBox.left; anchors.rightMargin: Tokens.filePanelGap
        anchors.verticalCenter: fieldBox.verticalCenter
        text: header.request.mode === "savefiles" ? "Save:" : "Save As:"
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    Rectangle {
        id: fieldBox
        x: header.fieldX; y: header.rowY
        width: Tokens.filePanelSaveFieldWidth; height: Tokens.filePanelFieldHeight
        radius: Tokens.filePanelFieldRadius
        color: header.request.mode === "savefiles" ? "transparent" : Tokens.filePanelField
        border.width: header.request.mode === "savefiles" ? 0 : nameInput.activeFocus ? 2 : 1
        border.color: nameInput.activeFocus ? Tokens.accent : Tokens.filePanelFieldStroke
        TextInput {
            id: nameInput
            visible: header.request.mode !== "savefiles"
            x: 7; width: parent.width - 14
            anchors.verticalCenter: parent.verticalCenter
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight
            selectedTextColor: color
            clip: true
            text: header.request.currentName
            Keys.onReturnPressed: header.panel.acceptPanel()
            Keys.onEnterPressed: header.panel.acceptPanel()
        }
        Text {
            visible: header.request.mode === "savefiles"
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            text: header.request.files.length === 1 ? header.request.files[0]
                  : header.request.files.length + " items (" + header.request.files.join(", ") + ")"
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            elide: Text.ElideRight
        }
    }
    Rectangle {   // disclosure: collapse to the small panel / expand to the browser
        id: disclosure
        anchors.left: fieldBox.right; anchors.leftMargin: Tokens.filePanelGap
        anchors.verticalCenter: fieldBox.verticalCenter
        width: Tokens.filePanelControlHeight; height: Tokens.filePanelControlHeight
        radius: height / 2
        color: discTap.pressed ? Tokens.filePanelControlPressed : Tokens.filePanelControl
        SFSymbol {
            anchors.centerIn: parent
            name: header.collapsed ? "chevron.down" : "chevron.up"
            pointSize: Tokens.filePanelChevronSymbol + 1
            color: Tokens.filePanelControlText
        }
        TapHandler { id: discTap; onTapped: header.panel.expanded = !header.panel.expanded }
    }

    Text {
        visible: header.collapsed
        anchors.right: where.left; anchors.rightMargin: Tokens.filePanelGap
        anchors.verticalCenter: where.verticalCenter
        text: "Where:"
        font: Tokens.bodyFont
        color: Tokens.labelPrimary
    }
    PanelPopup {
        id: where
        visible: header.collapsed
        x: header.fieldX
        y: header.rowY + Tokens.filePanelFieldHeight + Tokens.filePanelGap + 4
        width: Tokens.filePanelSaveFieldWidth
        function folderArt(url) { return AssetPaths.icon(AssetPaths.folderIcon(decodeURIComponent(String(url).replace(/^file:\/\//, ""))), Tokens.darkIcons, true) }
        iconSource: folderArt(value)
        value: header.panel.browser ? header.panel.browser.location : ""
        options: {
            const fav = [["Desktop", "desktop"], ["Documents", "documents"], ["Downloads", "downloads"]]
            const out = fav.map(f => ({ value: "file://" + Places.folder(f[1]), text: f[0], icon: folderArt(Places.folder(f[1])) }))
            out.push({ value: "file://" + Places.home, text: Places.userName, icon: folderArt(Places.home) })
            const cur = header.panel.browser ? header.panel.browser.location : ""
            if (cur !== "" && !out.some(o => o.value === cur))
                out.unshift({ value: cur, text: FileOps.displayName(cur), icon: folderArt(cur) })
            return out
        }
        onActivated: (v) => header.panel.browser.go(v)
    }

    Rectangle {
        visible: !header.collapsed
        anchors.bottom: parent.bottom
        width: parent.width; height: 1
        color: Tokens.filePanelSeparator
    }
}
