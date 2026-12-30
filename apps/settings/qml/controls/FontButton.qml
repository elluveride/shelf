import QtQuick
import QtQuick.Controls.Basic as B
import ShelfKit
import ShelfSettings

// A pop-up button with the installed fonts, each name in its own font, the default at the top. There can be hundreds: only the
// rows in sight exist, and typing goes to a name.
PopupButton {
    id: fb
    property bool fixed: false
    readonly property string standard: FontList.standard(fixed)   // what "" stands for
    ownMenu: true
    text: value === "" ? qsTr("%1 (Default)").arg(standard) : value
    onOpening: (byKey) => {
        fb.families = [""].concat(fb.fixed ? FontList.fixed() : FontList.text())
        list.currentIndex = fb.families.indexOf(fb.value)
        list.pointed = !byKey
        menu.open()
    }
    property var families: []

    B.Popup {
        id: menu
        objectName: "fontMenu"
        padding: 5
        focus: true
        modal: true; dim: false
        enter: MenuEnter {}
        property bool chosen: false
        exit: MenuExit { chosen: menu.chosen }
        x: fb.width - width + 8
        margins: Tokens.settingsMenuMargin
        width: Tokens.settingsFontMenuWidth
        height: Math.min(Tokens.settingsFontMenuHeight, fb.families.length * Tokens.settingsFontRow + 2 * padding)
        onAboutToShow: { chosen = false; typing.forget(); if (list.currentIndex >= 0) list.positionViewAtIndex(list.currentIndex, ListView.Center) }
        background: Rectangle {
            radius: Tokens.menuRadius
            color: Tokens.settingsMenu
            border.width: 1; border.color: Tokens.settingsMenuStroke
        }
        contentItem: ListView {
            id: list
            objectName: "fontList"
            property bool pointed: false        // by the pointer: it is in sight already
            property point seen: Qt.point(NaN, NaN)
            readonly property MenuBlink blink: MenuBlink {}
            MenuTyping { id: typing }
            focus: true
            clip: true
            model: fb.families
            keyNavigationEnabled: false
            highlightMoveDuration: 0
            Accessible.role: Accessible.PopupMenu
            Accessible.name: fb.Accessible.name
            Scroller { of: list }
            function choose(i) {
                if (i < 0 || i >= count) return
                currentIndex = i
                blink.choose(() => { const v = fb.families[i]; menu.chosen = true; menu.close(); if (v !== fb.value) fb.activated(v) })
            }
            function go(i) { pointed = false; currentIndex = Math.max(0, Math.min(count - 1, i)); positionViewAtIndex(currentIndex, ListView.Contain) }
            Keys.onPressed: (e) => {
                const page = Math.max(1, Math.floor(height / Tokens.settingsFontRow) - 1)
                if (e.key === Qt.Key_Down) go(currentIndex + 1)
                else if (e.key === Qt.Key_Up) go(currentIndex - 1)
                else if (e.key === Qt.Key_PageDown) go(currentIndex + page)
                else if (e.key === Qt.Key_PageUp) go(currentIndex - page)
                else if (e.key === Qt.Key_Home) go(0)
                else if (e.key === Qt.Key_End) go(count - 1)
                else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || (e.key === Qt.Key_Space && !typing.wantsSpace(fb.families))) choose(currentIndex)
                else if (e.text.length === 1 && e.text >= " " && !(e.modifiers & (Qt.ControlModifier | Qt.MetaModifier | Qt.AltModifier))) {
                    const i = typing.find(e.text, fb.families.map((f) => f || fb.standard), currentIndex)
                    if (i >= 0) go(i)
                } else return
                e.accepted = true
            }
            function under(p) { return p.x < 0 || p.x > width || p.y < 0 || p.y > height ? -1 : indexAt(p.x, contentY + p.y) }
            // press, drag to a name, let go
            property double openedAt: 0
            Connections { target: menu; function onAboutToShow() { list.openedAt = Date.now(); list.blink.ready(); list.seen = Qt.point(NaN, NaN) } }
            MenuHold {
                item: list
                active: menu.visible
                onMoved: (p) => { const i = list.under(list.mapFromItem(null, p.x, p.y)); if (i >= 0) list.currentIndex = i }
                onReleased: (p) => {
                    if (Date.now() - list.openedAt < Tokens.menuDragMs) return   // a click: that only opened it
                    const i = list.under(list.mapFromItem(null, p.x, p.y))
                    if (i >= 0) list.choose(i); else menu.close()
                }
            }
            HoverHandler {   // only a move takes the row from the keys
                onPointChanged: {
                    const p = point.position
                    if (!hovered || list.blink.running || (Math.abs(p.x - list.seen.x) < 0.5 && Math.abs(p.y - list.seen.y) < 0.5)) return
                    const first = isNaN(list.seen.x)
                    list.seen = Qt.point(p.x, p.y)
                    const i = list.under(p)
                    if (i >= 0 && !first) { list.pointed = true; list.currentIndex = i }
                }
            }
            delegate: Item {
                id: row
                required property string modelData
                required property int index
                readonly property bool lit: ListView.isCurrentItem && list.blink.lit
                width: ListView.view.width; height: Tokens.settingsFontRow
                Accessible.role: Accessible.MenuItem
                Accessible.name: name.text
                Accessible.checkable: true
                Accessible.checked: modelData === fb.value
                Accessible.focused: ListView.isCurrentItem
                Accessible.onPressAction: list.choose(index)
                Rectangle { visible: row.lit; anchors.fill: parent; radius: Tokens.menuRadius - 3; color: Tokens.accent }
                SFSymbol {
                    visible: row.modelData === fb.value
                    x: 6; anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"; pointSize: 10; color: name.color
                }
                Item {   // a font may be far taller than its letters: the line is cut to the row
                    x: 24; width: parent.width - x - 14; height: parent.height
                    clip: true
                    Text {
                        id: name
                        width: parent.width
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData === "" ? qsTr("%1 (Default)").arg(fb.standard) : row.modelData
                        textFormat: Text.PlainText
                        horizontalAlignment: Text.AlignLeft
                        font.family: row.modelData || (fb.fixed ? fb.standard : Tokens.fontFamilySymbols)
                        font.pixelSize: Tokens.bodyFont.pixelSize
                        elide: Text.ElideRight
                        color: row.lit ? "white" : Tokens.labelPrimary
                    }
                }
                TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: list.choose(row.index) }
            }
        }
    }
}
