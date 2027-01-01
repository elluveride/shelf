import QtQuick
import ShelfKit
import ShelfShell

// One menu panel (SPEC-cc-menus-switcher.md 2): 24 pt rows, 11 pt separators (line inset 16), radius 11, flat accent
// highlight r6 inset 5. Text starts 16.5 from the edge. A glyph column exists only when an item has an `icon`
// (only glyph rows are indented), a check column only when the menu has checkable items. Shortcuts are split:
// modifiers right-aligned, the keys centred in a column at the right, tertiary colour. No minimum width.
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
    // as wide as the widest glyph in it
    readonly property real glyphColumn: items.some((it) => !!it.appIcon || it.icon === "laptopcomputer" || it.icon === "person.2") ? Tokens.menuGlyphColumn : Tokens.menuGlyphColumnNarrow
    readonly property bool hasChecks: items.some((it) => it.checked !== undefined && it.checked !== null && !it.separator)
    // x of the label on a row (panel coordinates)
    readonly property real glyphX: Tokens.menuTextLeft
    readonly property real checkTextX: Tokens.menuTextLeft + Tokens.menuCheckColumn
    function textX(it) {
        if ((it.icon || it.appIcon) && hasGlyphs) return Tokens.menuTextLeft + glyphColumn + Tokens.menuGlyphGap
        return hasChecks ? checkTextX : Tokens.menuTextLeft
    }
    // the key column: as wide as the widest key (one character, or a word: "Space" in Music's Controls menu), the keys centred in it
    readonly property real keyWidth: items.reduce((w, it) => it.submenu || !it.shortcut ? w : Math.max(w, fmKey.advanceWidth(splitShortcut(it.shortcut).key)), 0)
    readonly property real keyColumn: keyWidth + Tokens.menuKeyRight
    readonly property bool fine: Screen.devicePixelRatio >= 2
    readonly property real hair: fine ? Tokens.menuRimWidth : Tokens.menuRimWidth * 2
    readonly property real drop: Screen.devicePixelRatio >= 2 ? Tokens.labelDrop : 0
    readonly property real keyX: width - keyColumn
    readonly property bool mirrored: LayoutMirroring.enabled
    function at(x, w) { return mirrored ? width - x - w : x }   // where something w wide goes that stands at x in a menu from left to right
    signal hovered(int index, real rowY, real x, real y)   // rowY: its top, x and y: the pointer, in the panel
    signal clicked(int index)
    signal geometryChanged()

    // width = widest row: text start + label + right part (shortcut columns / chevron / plain padding)
    FontMetrics { id: fmBody; font: Tokens.bodyFont }
    FontMetrics { id: fmHeader; font: Tokens.subheadlineStyleEmphasizedFont }
    FontMetrics { id: fmKey; font: Tokens.symbolFont }
    FontMetrics { id: fmMods; font.family: Tokens.fontFamilySymbols; font.pixelSize: Tokens.bodyFont.pixelSize; font.letterSpacing: Tokens.menuModifierGap }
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
        const w = textX(it) + (it.header ? fmHeader : fmBody).advanceWidth(it.text || "") + rightPart(it)
        return it.alt ? Math.max(w, rowWidth(Object.assign({}, it, it.alt, { alt: null }))) : w   // no jump on Option
    }
    width: Math.min(Tokens.menuMaxWidth, Math.ceil(items.reduce((w, it) => Math.max(w, rowWidth(it)), 0)))   // a longer title gets an ellipsis
    // A menu taller than its room scrolls: an arrow at the end where there is more, rows go by while the pointer rests on it
    property real maxHeight: Infinity
    height: Math.min(col.implicitHeight + 2 * Tokens.menuPadding, maxHeight)
    readonly property real most: Math.max(0, col.implicitHeight + 2 * Tokens.menuPadding - height)
    property real scrolled: 0
    onMostChanged: scrolled = Math.min(scrolled, most)
    readonly property bool more: scrolled < most - 0.5
    readonly property bool above: scrolled > 0.5
    function scrollTo(y) { scrolled = Math.max(0, Math.min(most, y)) }
    function reveal(i) {
        const r = col.children[i]
        if (!r || most <= 0) return
        const a = Tokens.menuArrowHeight, room = height - 2 * Tokens.menuPadding
        if (r.y - scrolled < a) scrollTo(r.y - (i > 0 ? a : 0))
        else if (r.y + r.height - scrolled > room - a) scrollTo(r.y + r.height + a - room)
    }
    readonly property int current: panelData.current
    property bool byPointer: false   // what the pointer is on is in sight already
    onCurrentChanged: if (!byPointer) reveal(current)
    function rowAt(x, y) {   // the row at a point of the panel; -1: none (its edge, an arrow)
        if (x < 0 || x > width || y < view.y || y >= view.y + view.height) return -1
        for (let i = 0; i < items.length; ++i) {
            const r = col.children[i]
            if (r && y >= rowY(i) && y < rowY(i) + r.height) return i
        }
        return -1
    }
    // Qt tells a still pointer's place again whenever something under it changes: only a move takes the selection from the keys
    property point seen: Qt.point(NaN, NaN)
    function point(i, x, y) {
        if (Math.abs(x - seen.x) < 0.5 && Math.abs(y - seen.y) < 0.5) return
        seen = Qt.point(x, y)
        byPointer = true; hovered(i, rowY(i), x, y); byPointer = false
    }
    onWidthChanged: geometryChanged()
    onHeightChanged: geometryChanged()
    onXChanged: geometryChanged()
    onYChanged: geometryChanged()

    function rowY(i) { return col.children[i] ? col.children[i].y + Tokens.menuPadding - scrolled : 0 }
    // "⇧⌘F" -> { mods: "⇧⌘", key: "F" }; "fn E" -> { mods: "fn", key: "E" }
    function splitShortcut(s) {
        if (!s) return { mods: "", key: "" }
        if (s.startsWith("fn ")) return { mods: "fn", key: s.slice(3) }
        let i = 0
        while (i < s.length && "⌃⌥⇧⌘".indexOf(s[i]) >= 0) ++i
        return { mods: s.slice(0, i), key: s.slice(i) }
    }

    Rectangle {   // 0.5 pt outer hairline (dark: near-black; light: soft darker outline)
        anchors { fill: parent; margins: -panel.hair }
        radius: Tokens.menuRadius + panel.hair
        color: "transparent"
        border.width: panel.hair
        border.color: panel.fine ? Tokens.menuOutlineFine : Tokens.menuOutline
    }
    Rectangle {   // over the blur, whose brightness and colour shelf-glass sets for menus (glass.menuTone)
        anchors.fill: parent
        radius: Tokens.menuRadius
        color: Tokens.reduceTransparency ? Tokens.menuReducedFill : Tokens.menuGlass
    }
    GlassRim {    // light inner rim, brightest on the top and bottom edge; at 2x one device pixel and half of the next, as Apple's
        anchors { fill: parent; margins: panel.fine ? -panel.hair / 2 : 0 }
        radius: Tokens.menuRadius
        lightX: 0; lightY: -1
        rimWidth: panel.fine ? panel.hair * 1.5 : panel.hair
        glowWidth: 1
        base: 0.35
        strength: panel.fine ? 0.42 : 0.65
        glow: 0
        color: Tokens.menuRim
    }
    MouseArea { anchors.fill: parent; onWheel: (w) => { if (panel.most > 0) { panel.seen = Qt.point(NaN, NaN); panel.scrollTo(panel.scrolled - w.angleDelta.y / 120 * Tokens.menuItemHeight) } } }  // clicks inside don't close

    property int dragWay: 0   // the arrow a held button is over: the pointer belongs to the bar then, not to this menu
    function dragOver(x, y) { dragWay = x < 0 || x > width ? 0 : above && y < view.y ? -1 : more && y >= view.y + view.height ? 1 : 0 }
    MenuArrow { objectName: "menuUp"; way: -1; y: Tokens.menuPadding; width: panel.width; visible: panel.above; dragged: panel.dragWay < 0; onStep: panel.scrollTo(panel.scrolled - Tokens.menuItemHeight) }
    MenuArrow { objectName: "menuDown"; y: panel.height - Tokens.menuPadding - height; width: panel.width; visible: panel.more; dragged: panel.dragWay > 0; onStep: panel.scrollTo(panel.scrolled + Tokens.menuItemHeight) }

    Item {
    id: view
    readonly property real from: Tokens.menuPadding + (panel.above ? Tokens.menuArrowHeight : 0)
    y: from
    width: panel.width
    height: panel.height - from - Tokens.menuPadding - (panel.more ? Tokens.menuArrowHeight : 0)
    clip: panel.most > 0
    Column {
        id: col
        x: Tokens.menuHighlightInset; y: Tokens.menuPadding - view.y - panel.scrolled
        width: panel.width - 2 * Tokens.menuHighlightInset
        Repeater {
            model: panel.items
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                // what it is while Option is held
                readonly property var now: panel.option && modelData.alt ? Object.assign({}, modelData, modelData.alt) : modelData
                width: col.width
                Accessible.role: modelData.separator ? Accessible.Separator : Accessible.MenuItem
                Accessible.name: isSearch ? "" : now.text || ""
                Accessible.description: now.shortcut || ""
                readonly property bool isSearch: modelData.search === true
                readonly property var sc: panel.splitShortcut(now.shortcut)
                readonly property real tx: panel.at(panel.textX(modelData), label.width) - col.x   // row coordinates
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
                    x: panel.at(panel.glyphX, width) - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: panel.drop
                    text: "\u2713"
                    font: Tokens.bodyFont
                    color: row.ink
                }
                AppIcon {   // app icon in the glyph column (Apple menu > Recent Items applications)
                    visible: !!row.modelData.appIcon && panel.hasGlyphs
                    x: panel.at(panel.glyphX + (panel.glyphColumn - width) / 2, width) - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    name: visible ? row.modelData.appIcon : ""
                    size: Tokens.menuAppIconSize
                }
                SFSymbol {   // glyph column (Golden Gate: Apple menu top 3, Settings…/Empty Trash…, Go locations)
                    visible: !!row.modelData.icon && panel.hasGlyphs
                    x: panel.at(panel.glyphX + (panel.glyphColumn - width) / 2, width) - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: panel.drop
                    name: row.modelData.icon || ""
                    pointSize: Tokens.menuGlyphSize * (row.modelData.icon === "laptopcomputer" ? Tokens.menuLaptop : 1)
                    color: row.ink
                }
                Text {
                    id: label
                    textFormat: Text.PlainText   // window and song titles
                    visible: !row.modelData.separator && !row.isSearch
                    x: row.tx
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: panel.drop
                    width: panel.width < Tokens.menuMaxWidth ? implicitWidth : Math.min(implicitWidth, panel.width - panel.textX(row.modelData) - (row.now.header ? Tokens.menuRightPadding : panel.rightPart(row.now)) + 1)
                    elide: Text.ElideMiddle
                    text: row.now.text || ""
                    // {header:true}: a section title (Dock stack menus: "Sort by", "Display as", ...)
                    font: row.modelData.header ? Tokens.subheadlineStyleEmphasizedFont : Tokens.bodyFont
                    color: row.ink
                }
                Text {   // modifiers, right-aligned against the key column
                    id: mods
                    visible: !row.modelData.separator && !row.isSearch && !row.modelData.submenu && !!row.sc.mods
                    x: (panel.mirrored ? Tokens.menuKeyRight : panel.keyX - Tokens.menuModifierKeyGap - implicitWidth) - col.x   // mirrored: \u2318 stays in front of its key
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: panel.drop
                    text: row.sc.mods
                    font.family: Tokens.fontFamilySymbols; font.pixelSize: Tokens.bodyFont.pixelSize
                    font.letterSpacing: Tokens.menuModifierGap
                    color: row.hot ? "white" : Tokens.labelTertiary
                }
                Text {   // key
                    visible: !row.modelData.separator && !row.isSearch && !row.modelData.submenu && !!row.sc.key
                    x: (panel.mirrored ? Tokens.menuKeyRight + (row.sc.mods ? mods.implicitWidth + Tokens.menuModifierKeyGap : 0) : panel.keyX) - col.x
                    width: panel.mirrored ? implicitWidth : panel.keyWidth
                    horizontalAlignment: Text.AlignHCenter
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: panel.drop
                    text: row.sc.key
                    font: Tokens.symbolFont
                    color: row.hot ? "white" : Tokens.labelTertiary
                }
                SFSymbol {   // submenu chevron: SF chevron.right, primary colour, right edge 21 pt from the panel edge
                    id: chev
                    // the stand-in's ink spans x 9..16 of its 24-unit box
                    visible: row.modelData.submenu === true
                    x: (panel.mirrored ? Tokens.menuChevronRight - width * 8 / 24 : panel.width - Tokens.menuChevronRight - width * 16 / 24) - col.x
                    anchors.verticalCenter: parent.verticalCenter
                    name: panel.mirrored ? "chevron.left" : "chevron.right"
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
                        Keys.onLeftPressed: (e) => { if (text === "") ShellState.menuStep(panel.mirrored ? 1 : -1); else e.accepted = false }
                        Keys.onRightPressed: (e) => { if (text === "") ShellState.menuStep(panel.mirrored ? -1 : 1); else e.accepted = false }
                        Keys.onUpPressed: panel.stepRequested(-1)
                        Keys.onDownPressed: panel.stepRequested(1)
                        Keys.onReturnPressed: if (panel.searchResults.length > 2 && panel.searchResults[2].id !== undefined) panel.clicked(2)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !row.isSearch
                    hoverEnabled: true
                    onEntered: panel.point(row.index, col.x + mouseX, panel.rowY(row.index) + mouseY)
                    onPositionChanged: (m) => panel.point(row.index, col.x + m.x, panel.rowY(row.index) + m.y)
                    onClicked: panel.clicked(row.index)
                }
            }
        }
    }
    }
}
