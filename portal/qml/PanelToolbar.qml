import QtQuick
import ShelfKit
import ShelfFinder

// The panel's toolbar (ref 27-Golden-Gate-TextEdit-Open.png, 63.5 pt band): back/forward capsule (48 x 24 pt) and
// the view pop-up on the left, the folder pop-up (229 pt, the folder and its parents) centred, Search on the right
// (195 pt), 20 pt side insets, a hairline below.
Rectangle {
    id: bar
    required property var panel
    readonly property var browser: panel.browser
    color: Tokens.filePanelContent
    height: Tokens.filePanelToolbarHeight
    property alias searchField: field

    WindowDragArea { window: bar.panel; anchors.fill: parent }

    Rectangle {
        id: nav
        x: Tokens.filePanelInset
        anchors.verticalCenter: parent.verticalCenter
        width: Tokens.filePanelNavWidth; height: Tokens.filePanelControlHeight
        radius: height / 2
        color: Tokens.filePanelControl
        Rectangle { anchors.centerIn: parent; width: 1; height: parent.height - 10; color: Tokens.filePanelSeparator }
        Row {
            anchors.fill: parent
            Repeater {
                model: [["chevron.left", "back"], ["chevron.right", "forward"]]
                Item {
                    required property var modelData
                    readonly property bool can: !!bar.browser && (modelData[1] === "back" ? bar.browser.canGoBack : bar.browser.canGoForward)
                    width: nav.width / 2; height: nav.height
                    SFSymbol {
                        anchors.centerIn: parent
                        name: parent.modelData[0]; pointSize: Tokens.filePanelSymbol
                        color: parent.can ? Tokens.finderGlyph : Tokens.finderGlyphDisabled
                    }
                    TapHandler {
                        enabled: parent.can
                        onTapped: parent.modelData[1] === "back" ? bar.browser.back() : bar.browser.forward()
                    }
                }
            }
        }
    }

    Rectangle {
        id: viewButton
        x: nav.x + nav.width + Tokens.filePanelGap
        anchors.verticalCenter: parent.verticalCenter
        width: Tokens.filePanelViewPopupWidth; height: Tokens.filePanelControlHeight
        radius: height / 2
        color: viewTap.pressed || viewMenu.opened ? Tokens.filePanelControlPressed : Tokens.filePanelControl
        readonly property var views: [{ value: "icons", text: "as Icons", symbol: "square.grid.2x2" },
                                      { value: "list", text: "as List", symbol: "list.bullet" },
                                      { value: "columns", text: "as Columns", symbol: "rectangle.split.3x1" },
                                      { value: "gallery", text: "as Gallery", symbol: "rectangle.bottomthird.inset.filled" }]
        readonly property var current: views.find(v => bar.browser && v.value === bar.browser.view) || views[0]
        Row {
            anchors.centerIn: parent
            spacing: 12
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: viewButton.current.symbol; pointSize: Tokens.filePanelSymbol; color: Tokens.finderGlyph }
            SFSymbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; pointSize: Tokens.filePanelChevronSymbol; color: Tokens.finderGlyph }
        }
        TapHandler { id: viewTap; onTapped: viewMenu.popupFor(viewButton) }
        PanelMenu {
            id: viewMenu
            items: viewButton.views.map(v => Object.assign({ checked: v === viewButton.current }, v))
            onPicked: (v) => bar.browser.setView(v)
        }
    }

    PanelPopup {
        id: pathPopup
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: (Tokens.filePanelViewPopupWidth - Tokens.filePanelSearchWidth) / 4
        width: Math.min(Tokens.filePanelPathPopupWidth, search.x - (viewButton.x + viewButton.width) - 2 * Tokens.filePanelGap)
        iconSource: AssetPaths.iconRevision < 0 ? "" : AssetPaths.icon(AssetPaths.folderIcon(bar.browser ? decodeURIComponent(bar.browser.location.replace(/^file:\/\//, "")) : ""), Tokens.darkIcons, true)
        value: bar.browser ? bar.browser.location : ""
        options: {
            if (!bar.browser) return []
            const out = []
            let u = bar.browser.location
            for (let guard = 0; u !== "" && guard < 40; ++guard) {
                out.push({ value: u, text: FileOps.displayName(u), icon: AssetPaths.icon(AssetPaths.folderIcon(decodeURIComponent(u.replace(/^file:\/\//, ""))), Tokens.darkIcons, true) })
                const p = FileOps.parentUrl(u)
                if (p === u) break
                u = p
            }
            return out
        }
        onActivated: (v) => bar.browser.go(v)
    }

    Rectangle {
        id: search
        anchors.right: parent.right; anchors.rightMargin: Tokens.filePanelInset
        anchors.verticalCenter: parent.verticalCenter
        readonly property real fieldWidth: Math.min(Tokens.filePanelSearchWidth, (bar.width - 2 * Tokens.filePanelInset) / 3)
        width: fieldWidth; height: Tokens.filePanelControlHeight + 2
        radius: Tokens.filePanelFieldRadius
        color: Tokens.filePanelContent
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? Tokens.accent : Tokens.filePanelSearchStroke
        SFSymbol {
            id: glass
            x: 8; anchors.verticalCenter: parent.verticalCenter
            name: "magnifyingglass"; pointSize: 12
            color: Tokens.labelSecondary
        }
        TextInput {
            id: field
            x: glass.x + glass.width + 6
            width: parent.width - x - 8
            anchors.verticalCenter: parent.verticalCenter
            font: Tokens.bodyFont
            color: Tokens.labelPrimary
            selectionColor: Tokens.textHighlight; selectedTextColor: color
            clip: true
            onTextChanged: if (bar.browser) bar.browser.search = text
            Keys.onEscapePressed: { text = ""; bar.browser.focusView() }
            Text {
                visible: field.text === ""
                text: "Search"
                font: Tokens.bodyFont
                color: Tokens.labelSecondary
            }
        }
    }

    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.filePanelSeparator }
}
