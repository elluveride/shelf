import QtQuick
import QtQuick.Controls.Basic as C
import ShelfKit
import ShelfFinder

// Finder's menus inside the window: item / background context menus, the toolbar Actions (…) menu and the
// Group (sort) menu. Golden Gate menu look: rounded panel, 22 pt rows, accent highlight, separators.
C.Popup {
    id: menu
    required property var browser
    property string kind: "item"
    padding: 5
    modal: false
    focus: true
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function popupAt(px, py, k) {
        kind = k
        x = Math.min(px, browser.width - implicitWidth - 8)
        y = Math.min(py, browser.height - implicitHeight - 8)
        open()
    }
    readonly property var b: browser
    readonly property var tagColors: [["Red", Tokens.finderTagRed], ["Orange", Tokens.finderTagOrange], ["Yellow", Tokens.finderTagYellow],
                                      ["Green", Tokens.finderTagGreen], ["Blue", Tokens.finderTagBlue], ["Purple", Tokens.finderTagPurple],
                                      ["Gray", Tokens.finderTagGray]]
    readonly property bool hasSel: b.selectionCount > 0
    readonly property var entries: {
        const sortItem = (key, title) => ({ text: title, checked: b.activeModel && b.activeModel.sortRole === key,
                                            run: () => { b.activeModel.sortRole = key } })
        if (kind === "sort")
            return [sortItem("name", "Name"), sortItem("kind", "Kind"), sortItem("modified", "Date Modified"), sortItem("size", "Size"),
                    { sep: true },
                    { text: "Ascending", checked: b.activeModel && b.activeModel.sortAscending, run: () => { b.activeModel.sortAscending = true } },
                    { text: "Descending", checked: b.activeModel && !b.activeModel.sortAscending, run: () => { b.activeModel.sortAscending = false } }]
        const view = [
            { text: FinderConfig.showPathBar ? "Hide Path Bar" : "Show Path Bar", run: () => { FinderConfig.showPathBar = !FinderConfig.showPathBar } },
            { text: FinderConfig.showStatusBar ? "Hide Status Bar" : "Show Status Bar", run: () => { FinderConfig.showStatusBar = !FinderConfig.showStatusBar } },
            { text: FinderConfig.showHidden ? "Hide Hidden Files" : "Show Hidden Files", run: () => { FinderConfig.showHidden = !FinderConfig.showHidden } }]
        const itemCmds = [
            { text: "Open", enabled: hasSel, run: () => b.openSelection() },
            { sep: true },
            { text: "Move to Trash", enabled: hasSel && b.scheme !== "trash" && b.scheme !== "applications", run: () => b.trashSelection() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { text: "Rename", enabled: b.selectionCount === 1 && b.writable, run: () => b.startRename() },
            { text: "Copy", enabled: hasSel, run: () => b.copySelection() }]
        const bgCmds = [
            { text: "New Folder", enabled: b.writable, run: () => b.newFolder() },
            { sep: true },
            { text: "Get Info", run: () => b.getInfo() },
            { text: "Paste Item", enabled: b.writable && FileOps.canPaste, run: () => b.paste(false) }]
        if (b.scheme === "trash")
            bgCmds.push({ sep: true }, { text: "Empty Trash", enabled: FileOps.trashFull, run: () => b.app.confirmEmptyTrash() })
        if (kind === "share")   // no share sheet on Linux: the useful hand-offs for the selection
            return [{ text: "Quick Look", enabled: hasSel, run: () => b.quickLook() },
                    { text: "Open", enabled: hasSel, run: () => b.openSelection() },
                    { text: "Copy", enabled: hasSel, run: () => b.copySelection() }]
        if (kind === "tags") {   // toggles a Finder tag on every selected item (xattr user.xdg.tags)
            const urls = b.selectedUrls()
            const first = urls.length > 0 ? FileOps.tags(urls[0]) : []
            return menu.tagColors.map(t => ({ text: t[0], dot: t[1], checked: first.indexOf(t[0]) >= 0, enabled: hasSel && b.writable,
                                              run: () => FileOps.setTag(urls, t[0], first.indexOf(t[0]) < 0) }))
        }
        if (kind === "item") return itemCmds
        if (kind === "background") return bgCmds.concat([{ sep: true }], view)
        return [{ text: "New Folder", enabled: b.writable, run: () => b.newFolder() }, { sep: true }]
            .concat(itemCmds.slice(2), [{ sep: true }], view)
    }

    background: Rectangle {
        radius: 10
        color: Tokens.settingsMenu
        border.width: 1
        border.color: Tokens.settingsMenuStroke
    }
    contentItem: Column {
        width: 220
        Repeater {
            model: menu.entries
            Item {
                id: it
                required property var modelData
                readonly property bool ok: modelData.enabled !== false
                width: 220
                height: modelData.sep ? 11 : Tokens.settingsMenuItemHeight
                Rectangle {
                    visible: !!it.modelData.sep
                    anchors.centerIn: parent
                    width: parent.width - 20; height: 1
                    color: Tokens.separator
                }
                Rectangle {
                    visible: !it.modelData.sep && hover.hovered && it.ok
                    anchors.fill: parent
                    radius: 5
                    color: Tokens.accent
                }
                Rectangle {   // tag colour
                    visible: !!it.modelData.dot
                    x: 30; anchors.verticalCenter: parent.verticalCenter
                    width: Tokens.finderTagDot; height: width; radius: width / 2
                    color: it.modelData.dot || "transparent"
                }
                SFSymbol {
                    visible: !!it.modelData.checked
                    x: 6; anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"; pointSize: 10
                    color: hover.hovered ? "white" : Tokens.labelPrimary
                }
                Text {
                    visible: !it.modelData.sep
                    x: it.modelData.dot ? 30 + Tokens.finderTagDot + 8 : 22; anchors.verticalCenter: parent.verticalCenter
                    text: it.modelData.text || ""
                    font: Tokens.bodyFont
                    color: !it.ok ? Tokens.labelTertiary : hover.hovered ? "white" : Tokens.labelPrimary
                }
                HoverHandler { id: hover; enabled: !it.modelData.sep }
                TapHandler {
                    enabled: !it.modelData.sep && it.ok
                    onTapped: { menu.close(); it.modelData.run() }
                }
            }
        }
    }
}
