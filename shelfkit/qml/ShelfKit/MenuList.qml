import QtQuick

// The rows of a menu inside a window (pop-up buttons, "..." menus, Finder's context menus), the content of a Popup:
//   items: [{ text, note, checked, enabled, sep, dot, icon, symbol, sub }]
// Arrows, Home, End, Return and Space, typing selects by name, one blink on choosing, press-drag-release, and arrows at the
// ends of a menu that is longer than maxHeight. The menu bar's panels are shell/menubar/MenuPanel.qml.
Item {
    id: list
    property var items: []
    property real rowHeight: Tokens.settingsMenuItemHeight
    property real sepHeight: Tokens.menuSeparatorHeight
    property real minWidth: 0
    property real fixedWidth: 0        // > 0: long names are cut
    property real maxHeight: Infinity
    property real rowRadius: Tokens.menuRadius - 3
    property real textLeft: 24
    property bool strong: true         // false: the keyboard is in another list beside it
    property bool open: false          // bind to the popup's visible
    property int at: -1                // the row the pointer or the keyboard is on
    property bool keep: false          // stay on the row when the pointer leaves (its submenu is open)
    property var holdsBack: null       // (i, x, y) => true: the pointer only crosses row i (MenuAim)
    readonly property MenuBlink blink: MenuBlink {}
    signal picked(int i)               // after the blink
    signal wantsSub(int i)
    signal pointed(int i)

    function works(i) { return i >= 0 && i < items.length && !items[i].sep && items[i].enabled !== false }
    function step(by) {
        let i = at < 0 ? (by > 0 ? 0 : items.length - 1) : at + by
        while (i >= 0 && i < items.length && !works(i)) i += by
        if (works(i)) at = i
    }
    function toEnd(by) { at = -1; step(by) }
    function choose(i) {
        if (!works(i)) return
        if (items[i].sub) { at = i; wantsSub(i); return }
        at = i
        blink.choose(() => list.picked(i))
    }
    MenuTyping { id: typing }
    function names() { return items.map((it, i) => works(i) ? String(it.text || "") : "") }
    function key(e) {   // true: it was one of the menu's
        if (blink.running) return true
        if (e.key === Qt.Key_Down) step(1)
        else if (e.key === Qt.Key_Up) step(-1)
        else if (e.key === Qt.Key_Home || e.key === Qt.Key_PageUp) toEnd(1)
        else if (e.key === Qt.Key_End || e.key === Qt.Key_PageDown) toEnd(-1)
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || (e.key === Qt.Key_Space && !typing.wantsSpace(names()))) choose(at)
        else if (e.text.length === 1 && e.text >= " " && !(e.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier))) {
            const i = typing.find(e.text, names(), at)
            if (i >= 0) at = i
        } else return false
        return true
    }
    Keys.onPressed: (e) => e.accepted = key(e)
    Accessible.role: Accessible.PopupMenu

    property double openedAt: 0
    onOpenChanged: {
        if (!open) { blink.stop(); dragWay = 0; return }
        blink.ready(); typing.forget()
        openedAt = Date.now(); dragged = false; seen = Qt.point(NaN, NaN)
    }

    FontMetrics { id: metrics; font: Tokens.bodyFont }
    function textAt(it) { return textLeft + (it.dot ? 4 + Tokens.finderTagDot + 8 : it.icon || it.symbol ? 22 : 0) }
    implicitWidth: fixedWidth > 0 ? fixedWidth
        : Math.ceil(items.reduce((w, it) => it.sep ? w : Math.max(w, textAt(it) + metrics.advanceWidth(it.text || "") + (it.note ? metrics.advanceWidth(it.note) + 24 : 0) + (it.sub ? 28 : 16)), minWidth))
    implicitHeight: Math.min(col.implicitHeight, maxHeight)

    // ---- longer than its room
    readonly property real most: Math.max(0, col.implicitHeight - height)
    property real scrolled: 0
    onMostChanged: scrolled = Math.min(scrolled, most)
    readonly property bool above: scrolled > 0.5
    readonly property bool more: scrolled < most - 0.5
    function scrollTo(y) { scrolled = Math.max(0, Math.min(most, y)) }
    function rowY(i) { return items.slice(0, i).reduce((y, it) => y + (it.sep ? sepHeight : rowHeight), 0) }
    function reveal(i) {
        if (i < 0 || most <= 0) return
        const y = rowY(i), a = Tokens.menuArrowHeight
        if (y - scrolled < a) scrollTo(i > 0 ? y - a : 0)
        else if (y + rowHeight - scrolled > height - a) scrollTo(y + rowHeight + a - height)
    }
    property bool byPointer: false     // what the pointer is on is in sight already
    onAtChanged: if (!byPointer) reveal(at)

    function rowAt(x, y) {
        if (x < 0 || x > width || y < view.y || y >= view.y + view.height) return -1
        let top = -scrolled
        for (let i = 0; i < items.length; ++i) {
            const h = items[i].sep ? sepHeight : rowHeight
            if (y >= top && y < top + h) return i
            top += h
        }
        return -1
    }
    // Qt tells a still pointer's place again whenever something under it changes: only a move takes the selection from the keys
    property point seen: Qt.point(NaN, NaN)
    function point(x, y) {
        if (blink.running || (Math.abs(x - seen.x) < 0.5 && Math.abs(y - seen.y) < 0.5)) return
        seen = Qt.point(x, y)
        const i = rowAt(x, y)
        if (i === at || (i < 0 && keep) || (holdsBack && holdsBack(i, x, y))) return
        pointTo(i)
    }
    function pointTo(i) {
        byPointer = true
        at = works(i) ? i : -1
        byPointer = false
        pointed(at)
    }

    // ---- the button that opened the menu is still down
    property bool dragged: false
    property int dragWay: 0
    MenuHold {
        item: list
        active: list.open
        onMoved: (p) => list.dragTo(list.mapFromItem(null, p.x, p.y))
        onReleased: (p) => list.dropAt(list.mapFromItem(null, p.x, p.y))
    }
    function dragTo(p) {
        const inside = p.x >= 0 && p.x <= width
        dragWay = !inside ? 0 : above && p.y < view.y ? -1 : more && p.y >= view.y + view.height ? 1 : 0
        point(p.x, p.y)
    }
    signal droppedOutside()            // nothing of this list was under it
    function dropAt(p) {
        dragWay = 0
        if (Date.now() - openedAt < Tokens.menuDragMs) return   // a click: that only opened it
        const i = rowAt(p.x, p.y)
        if (i < 0) droppedOutside()
        else if (works(i) && !items[i].sub) choose(i)
    }

    MenuArrow { objectName: "menuUp"; way: -1; width: list.width; visible: list.above; dragged: list.dragWay < 0; onStep: list.scrollTo(list.scrolled - list.rowHeight) }
    MenuArrow { objectName: "menuDown"; y: list.height - height; width: list.width; visible: list.more; dragged: list.dragWay > 0; onStep: list.scrollTo(list.scrolled + list.rowHeight) }

    Item {
        id: view
        y: list.above ? Tokens.menuArrowHeight : 0
        width: list.width
        height: list.height - y - (list.more ? Tokens.menuArrowHeight : 0)
        clip: list.most > 0
        HoverHandler {
            onPointChanged: if (hovered) list.point(point.position.x, view.y + point.position.y)
            onHoveredChanged: if (!hovered && !list.keep && !list.blink.running) list.pointTo(-1)
        }
        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: (p) => list.choose(list.rowAt(p.position.x, view.y + p.position.y))
        }
        WheelHandler { enabled: list.most > 0; onWheel: (w) => { list.seen = Qt.point(NaN, NaN); list.scrollTo(list.scrolled - w.angleDelta.y / 120 * list.rowHeight) } }
        Column {
            id: col
            y: -view.y - list.scrolled
            width: parent.width
            Repeater {
                id: rows
                model: list.items
                Item {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool sep: !!modelData.sep
                    readonly property bool ok: !sep && modelData.enabled !== false
                    readonly property bool lit: list.at === index && ok && list.blink.lit
                    readonly property color ink: !ok ? Tokens.labelTertiary : lit && list.strong ? "white" : Tokens.labelPrimary
                    width: list.width; height: sep ? list.sepHeight : list.rowHeight
                    Accessible.ignored: sep
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: (modelData.text || "") + (modelData.note ? ", " + modelData.note : "")
                    Accessible.checked: !!modelData.checked
                    Accessible.focused: list.at === index && list.strong
                    Accessible.onPressAction: list.choose(index)
                    Rectangle { visible: row.sep; anchors.centerIn: parent; width: parent.width - 20; height: 1; color: Tokens.separator }
                    Rectangle { visible: row.lit; anchors.fill: parent; radius: list.rowRadius; color: list.strong ? Tokens.accent : Tokens.finderSelectionInactive }
                    SFSymbol {
                        visible: !!row.modelData.checked
                        anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
                        name: "checkmark"; pointSize: 10; color: row.ink
                    }
                    TagShape {   // a tag's colour
                        name: row.modelData.text || ""
                        visible: !!row.modelData.dot
                        anchors { left: parent.left; leftMargin: list.textLeft + 4; verticalCenter: parent.verticalCenter }
                        width: Tokens.finderTagDot
                        color: row.modelData.dot || "transparent"
                    }
                    Image {
                        visible: !!row.modelData.icon
                        anchors { left: parent.left; leftMargin: list.textLeft; verticalCenter: parent.verticalCenter }
                        width: 16; height: 16; sourceSize: Qt.size(32, 32)
                        source: row.modelData.icon || ""
                    }
                    SFSymbol {
                        visible: !row.modelData.icon && !!row.modelData.symbol
                        anchors { left: parent.left; leftMargin: list.textLeft; verticalCenter: parent.verticalCenter }
                        name: row.modelData.symbol || ""; pointSize: 12
                        color: row.lit ? "white" : Tokens.accent
                    }
                    Text {
                        id: label
                        visible: !row.sep
                        anchors { left: parent.left; leftMargin: list.textAt(row.modelData); verticalCenter: parent.verticalCenter }
                        width: Math.min(implicitWidth, row.width - list.textAt(row.modelData) - note.width - note.anchors.rightMargin - 4)
                        text: row.modelData.text || ""; font: Tokens.bodyFont; color: row.ink; elide: Text.ElideRight
                    }
                    Text {
                        id: note
                        anchors { right: parent.right; rightMargin: row.modelData.sub ? 20 : 8; verticalCenter: parent.verticalCenter }
                        text: row.modelData.note || ""; font: Tokens.bodyFont
                        color: row.lit && list.strong ? "white" : Tokens.labelSecondary
                    }
                    SFSymbol {
                        visible: !!row.modelData.sub
                        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        name: list.LayoutMirroring.enabled ? "chevron.left" : "chevron.right"; pointSize: 9; color: row.lit ? "white" : row.ok ? Tokens.labelSecondary : Tokens.labelTertiary
                    }
                }
            }
        }
    }
    function rowItem(i) { return rows.itemAt(i) }
}
