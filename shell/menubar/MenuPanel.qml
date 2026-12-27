import QtQuick
import ShelfKit
import ShelfShell

// One menu panel (SPEC-cc-menus-switcher.md 2): 24 pt rows, 11 pt separators (line inset 16), radius 11, flat accent
// highlight r6 inset 5. Text starts 16.5 from the edge. A glyph column exists only when an item has an `icon`
// (only glyph rows are indented), a check column only when the menu has checkable items. Shortcuts are split:
// modifiers right-aligned, the key left-aligned in a column at panel.right - 26, tertiary colour. No minimum width.
// A {search:true} item renders the Help menu search field; its results are the app's menu items.
Item {
    id: panel
    readonly property bool isTile: true
    property int level: 0
    property var panelData
    readonly property var items: helpQuery.length ? searchResults : panelData.items
    property string helpQuery: ""
    property bool option: false      // the Option key is held: items show their `alt`
    property bool highlight: true   // off while the chosen item blinks
    signal stepRequested(int delta)  // Up/Down in Help's search field
    readonly property var searchResults: {
        const hits = AppMenu.searchAll(helpQuery)
        const out = [panelData.items[0], { separator: true }]
        for (const h of hits.slice(0, 12)) out.push({ id: h.id, dbus: true, text: h.path })
        if (!hits.length) out.push({ text: "No Results", disabled: true })
        return out
    }
    readonly property bool hasGlyphs: items.some((it) => !!it.icon || !!it.appIcon)
    readonly property bool hasChecks: items.some((it) => it.checked !== undefined && it.checked !== null && !it.separator)
    // x of the label on a row (panel coordinates)
    readonly property real glyphX: Tokens.menuTextLeft
    readonly property real checkTextX: Tokens.menuTextLeft + Tokens.menuCheckColumn
    function textX(it) {
        if ((it.icon || it.appIcon) && hasGlyphs) return Tokens.menuTextLeft + Tokens.menuGlyphColumn + Tokens.menuGlyphGap
        return hasChecks ? checkTextX : Tokens.menuTextLeft
    }
    // the key column: one character, wider for a word ("Space" in Music's Controls menu)
    readonly property real keyColumn: items.reduce((w, it) => {
        const key = it.submenu ? "" : splitShortcut(it.shortcut).key
        return key.length > 1 ? Math.max(w, fmBody.advanceWidth(key) + Tokens.menuRightPadding) : w
    }, Tokens.menuKeyColumnRight)
    readonly property real keyX: width - keyColumn
    signal hovered(int index, real rowY)
    signal clicked(int index)
    signal geometryChanged()

    // width = widest row: text start + label + right part (shortcut columns / chevron / plain padding)
    FontMetrics { id: fmBody; font: Tokens.bodyFont }
    FontMetrics { id: fmHeader; font: Tokens.subheadlineStyleEmphasizedFont }
    FontMetrics { id: fmMods; font.family: Tokens.bodyFont.family; font.pixelSize: Tokens.bodyFont.pixelSize; font.letterSpacing: Tokens.menuModifierGap }
    function chevronInk() { return Math.round(Tokens.menuChevronSize * 1.25) * 7 / 24 }
    function rightPart(it) {
        if (it.submenu) return Tokens.menuLabelShortcutGap + Tokens.menuChevronRight + chevronInk()
        const sc = splitShortcut(it.shortcut)
        if (it.shortcut) return Tokens.menuLabelShortcutGap + (sc.mods ? fmMods.advanceWidth(sc.mods) + Tokens.menuModifierKeyGap : 0)
                                + keyColumn
        return Tokens.menuRightPadding
    }
    function rowWidth(it) {
        if (it.separator) return 0
        if (it.search) return 220
        return textX(it) + (it.header ? fmHeader : fmBody).advanceWidth(it.text || "") + rightPart(it)
                         + (it.alt ? Math.max(0, fmBody.advanceWidth(it.alt.text) - fmBody.advanceWidth(it.text)) : 0)   // no jump on Option
    }
    width: Math.ceil(items.reduce((w, it) => Math.max(w, rowWidth(it)), 0))
    height: col.implicitHeight + 2 * Tokens.menuPadding
    onWidthChanged: geometryChanged()
    onHeightChanged: geometryChanged()
    onXChanged: geometryChanged()
    onYChanged: geometryChanged()

    function rowY(i) { return col.children[i] ? col.children[i].y + Tokens.menuPadding : 0 }
    // "⇧⌘F" -> { mods: "⇧⌘", key: "F" }; "fn E" -> { mods: "fn", key: "E" }
    function splitShortcut(s) {
        if (!s) return { mods: "", key: "" }
        if (s.startsWith("fn ")) return { mods: "fn", key: s.slice(3) }
        let i = 0
        while (i < s.length && "⌃⌥⇧⌘".indexOf(s[i]) >= 0) ++i
        return { mods: s.slice(0, i), key: s.slice(i) }
    }

    Rectangle {   // 0.5 pt outer hairline (dark: near-black; light: soft darker outline)
        anchors { fill: parent; margins: -Tokens.menuRimWidth * 2 }
        radius: Tokens.menuRadius + Tokens.menuRimWidth * 2
        color: "transparent"
        border.width: Tokens.menuRimWidth * 2
        border.color: Tokens.menuOutline
    }
    Rectangle {   // veil over the saturated blur (light: white ~72%, dark: black ~40%)
        anchors.fill: parent
        radius: Tokens.menuRadius
        color: Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.menuVeil
    }
    GlassRim {    // light inner rim, brightest on the top edge
        anchors.fill: parent
        radius: Tokens.menuRadius
        lightX: 0; lightY: -1
        rimWidth: Tokens.menuRimWidth * 2
        glowWidth: 1
        base: 0.35
        strength: 0.65
        glow: 0
        color: Tokens.menuRim
    }
    MouseArea { anchors.fill: parent }  // clicks inside don't close

    Column {
        id: col
        x: Tokens.menuHighlightInset; y: Tokens.menuPadding
        width: parent.width - 2 * Tokens.menuHighlightInset
        Repeater {
            model: panel.items
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                width: col.width
                readonly property bool isSearch: modelData.search === true
                readonly property var sc: panel.splitShortcut(modelData.shortcut)
                readonly property real tx: panel.textX(modelData) - col.x   // row coordinates
                height: modelData.separator ? Tokens.menuSeparatorHeight : isSearch ? 30 : Tokens.menuItemHeight
                readonly property bool hot: panel.highlight && panel.panelData.current === index && !modelData.separator && !modelData.disabled && !isSearch
                // info: greyed out, but there to be read (the song in Music's Dock menu)
                readonly property color ink: hot ? "white" : modelData.header || modelData.info ? Tokens.glassSecondary
                                             : modelData.disabled ? Tokens.labelTertiary : Tokens.labelPrimary

                Rectangle {
                    visible: row.modelData.separator === true
                    x: Tokens.menuSeparatorInset - col.x
                    width: panel.width - 2 * Tokens.menuSeparatorInset
                    anchors.verticalCenter: parent.verticalCenter
                    height: 1
                    color: Tokens.separator
                }
                Rectangle { anchors.fill: parent; radius: Tokens.menuHighlightRadius; color: Tokens.accent; visible: row.hot }
                Text {   // checkmark column (only reserved when the menu has checkable items)
                    visible: row.modelData.checked === true && !row.modelData.icon
                    x: panel.glyphX - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    text: "\u2713"
                    font: Tokens.bodyFont
                    color: row.ink
                }
                AppIcon {   // app icon in the glyph column (Apple menu > Recent Items applications)
                    visible: !!row.modelData.appIcon && panel.hasGlyphs
                    x: panel.glyphX - col.x + (Tokens.menuGlyphColumn - width) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: visible ? row.modelData.appIcon : ""
                    size: Tokens.menuAppIconSize
                }
                SFSymbol {   // glyph column (Golden Gate: Apple menu top 3, Settings…/Empty Trash…, Go locations)
                    visible: !!row.modelData.icon && panel.hasGlyphs
                    x: panel.glyphX - col.x + (Tokens.menuGlyphColumn - width) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: row.modelData.icon || ""
                    pointSize: Tokens.menuGlyphSize
                    color: row.ink
                }
                Text {
                    id: label
                    textFormat: Text.PlainText   // window and song titles
                    visible: !row.modelData.separator && !row.isSearch
                    x: row.tx
                    anchors.verticalCenter: parent.verticalCenter
                    text: (panel.option && row.modelData.alt ? row.modelData.alt.text : row.modelData.text) || ""
                    // {header:true}: a section title (Dock stack menus: "Sort by", "Display as", ...)
                    font: row.modelData.header ? Tokens.subheadlineStyleEmphasizedFont : Tokens.bodyFont
                    color: row.ink
                }
                Text {   // modifiers, right-aligned against the key column
                    id: mods
                    visible: !row.modelData.separator && !row.isSearch && !row.modelData.submenu && !!row.sc.mods
                    x: panel.keyX - Tokens.menuModifierKeyGap - implicitWidth - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.sc.mods
                    font.family: Tokens.bodyFont.family; font.pixelSize: Tokens.bodyFont.pixelSize
                    font.letterSpacing: Tokens.menuModifierGap
                    color: row.hot ? "white" : Tokens.labelTertiary
                }
                Text {   // key, left-aligned in its column
                    visible: !row.modelData.separator && !row.isSearch && !row.modelData.submenu && !!row.sc.key
                    x: panel.keyX - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.sc.key
                    font: Tokens.bodyFont
                    color: row.hot ? "white" : Tokens.labelTertiary
                }
                SFSymbol {   // submenu chevron: SF chevron.right, primary colour, right edge 21 pt from the panel edge
                    id: chev
                    // the stand-in's ink spans x 9..16 of its 24-unit box
                    visible: row.modelData.submenu === true
                    x: panel.width - Tokens.menuChevronRight - width * 16 / 24 - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron.right"
                    pointSize: Tokens.menuChevronSize
                    color: row.hot ? "white" : row.modelData.disabled ? Tokens.labelTertiary : Tokens.labelPrimary
                }
                Rectangle {   // Help menu search field
                    visible: row.isSearch
                    anchors { fill: parent; margins: 4 }
                    radius: height / 2
                    color: Tokens.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)
                    border.width: 1
                    border.color: field.activeFocus ? Tokens.accent : Tokens.separator
                    SFSymbol {
                        id: mag
                        anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
                        name: "magnifyingglass"; pointSize: 10; color: Tokens.labelSecondary
                    }
                    TextInput {
                        id: field
                        anchors { left: mag.right; leftMargin: 6; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        font: Tokens.bodyFont
                        color: Tokens.labelPrimary
                        clip: true
                        onTextChanged: panel.helpQuery = text
                        Component.onCompleted: if (row.isSearch) forceActiveFocus()
                        Keys.onEscapePressed: ShellState.openMenu = ""
                        Keys.onLeftPressed: (e) => { if (text === "") ShellState.menuStep(-1); else e.accepted = false }
                        Keys.onRightPressed: (e) => { if (text === "") ShellState.menuStep(1); else e.accepted = false }
                        Keys.onUpPressed: panel.stepRequested(-1)
                        Keys.onDownPressed: panel.stepRequested(1)
                        Keys.onReturnPressed: if (panel.searchResults.length > 2 && panel.searchResults[2].id !== undefined) panel.clicked(2)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !row.isSearch
                    hoverEnabled: true
                    onEntered: panel.hovered(row.index, row.y)
                    onClicked: panel.clicked(row.index)
                }
            }
        }
    }
}
